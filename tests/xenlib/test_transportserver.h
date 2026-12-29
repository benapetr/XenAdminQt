#ifndef TEST_TRANSPORTSERVER_H
#define TEST_TRANSPORTSERVER_H

#include <QAtomicInt>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <utility>
#include <QJsonObject>
#include <QSemaphore>
#include <QMutex>
#include <QSslCertificate>
#include <QSslKey>
#include <QSslSocket>
#include <QTcpServer>
#include <QThread>
#include <QVector>
#include <functional>

// Local TLS peer for transport tests. It counts received requests, so an
// accidental replay of a mutation is observable without a real XAPI server.
class TransportTestServer : public QThread
{
public:
    // The replies are for the test's own requests, in order. What a login asks for by itself is
    // answered with null and doesn't use up a reply.
    enum Reply { Close, PeerClose, Truncated, Malformed, HttpError, Chunked, ApiFailure, Login, AgilityFailure, PermissionFailure,
                 DiskDevices, EmptyDevices, CreatedVDI, CreatedVBD, RunningVM, BootDevice, PlugAllowed };

    TransportTestServer(const QString& certPath, const QString& keyPath, QVector<Reply> replies)
        : m_replies(std::move(replies))
    {
        // On macOS, Qt would otherwise import the test key into the user's login keychain, which
        // blocks the handshake until the user lets each newly built test binary use it
        qputenv("QT_SSL_USE_TEMPORARY_KEYCHAIN", "1");

        QFile cert(certPath), key(keyPath);
        if (cert.open(QIODevice::ReadOnly) && key.open(QIODevice::ReadOnly))
        {
            this->m_certificate = QSslCertificate(cert.readAll());
            this->m_key = QSslKey(key.readAll(), QSsl::Rsa);
        }
    }

    ~TransportTestServer() override
    {
        this->m_stop.storeRelease(1);
        this->wait();
    }

    //! Who logs in is not a superuser, but has these permissions. To be called before startListening().
    void setPermissions(const QStringList& permissions) { this->m_permissions = QJsonArray::fromStringList(permissions); }

    //! Leave connections open after an answer, like a real server. To be called before startListening().
    void setKeepAlive() { this->m_keepAlive = true; }

    //! Answers requests by what they ask for. Returns false for those that get the next of the replies. Called on the
    //! server's threads. To be set before startListening().
    using Handler = std::function<bool(const QString& method, const QJsonArray& params, QJsonValue& result)>;
    //! An object with only "api_error", a list, makes the call fail. One with "cut_off" gets no answer, the connection is closed.
    void setHandler(const Handler& handler) { this->m_handler = handler; }

    int startListening()
    {
        if (this->m_certificate.isNull() || this->m_key.isNull())
            return 0;
        this->start();
        return this->m_ready.tryAcquire(1, 3000) ? this->m_port.loadAcquire() : 0;
    }

    int requests() const { return this->m_requests.loadAcquire(); }
    int connections() const { return this->m_connections.loadAcquire(); }
    QList<QJsonObject> recordedRequests() const
    {
        QMutexLocker locker(&this->m_recordsMutex);
        return this->m_records;
    }

protected:
    void run() override
    {
        // Each connection has a thread of its own: some operations open several at once, and the
        // ones that are idle must not keep the others from being answered
        class Listener : public QTcpServer
        {
        public:
            std::function<void(qintptr)> serve;
            QList<QThread*> threads;
        protected:
            void incomingConnection(qintptr descriptor) override
            {
                const std::function<void(qintptr)> work = this->serve;
                this->threads.append(QThread::create([work, descriptor]() { work(descriptor); }));
                this->threads.last()->start();
            }
        } server;
        server.serve = [this](qintptr descriptor) { this->serve(descriptor); };
        if (server.listen(QHostAddress::LocalHost, 0))
            this->m_port.storeRelease(server.serverPort());
        this->m_ready.release();

        while (server.isListening() && !this->m_stop.loadAcquire())
            server.waitForNewConnection(100);

        this->m_stop.storeRelease(1);
        for (QThread* thread : std::as_const(server.threads))
        {
            thread->wait();
            delete thread;
        }
    }

private:
    void serve(qintptr descriptor)
    {
        QSslSocket socket;
        socket.setLocalCertificate(this->m_certificate);
        socket.setPrivateKey(this->m_key);
        socket.setPeerVerifyMode(QSslSocket::VerifyNone);
        if (!socket.setSocketDescriptor(descriptor))
            return;
        this->m_connections.fetchAndAddOrdered(1);
        socket.startServerEncryption();
        if (!socket.isEncrypted() && !socket.waitForEncrypted(2000))
            return;

        QByteArray input;
        while (!this->m_stop.loadAcquire() && socket.state() == QAbstractSocket::ConnectedState)
        {
            if (socket.bytesAvailable() == 0 && !socket.waitForReadyRead(100))
                continue;
            input += socket.readAll();
            const int end = input.indexOf("\r\n\r\n");
            if (end < 0)
                continue;
            int length = 0;
            for (const QByteArray& line : input.left(end).split('\n'))
            {
                if (line.toLower().startsWith("content-length:"))
                    length = line.mid(line.indexOf(':') + 1).trimmed().toInt();
            }
            if (input.size() < end + 4 + length)
                continue;
            const QJsonObject request = QJsonDocument::fromJson(input.mid(end + 4, length)).object();
            input.remove(0, end + 4 + length);
            {
                QMutexLocker locker(&this->m_recordsMutex);
                this->m_records.append(request);
            }
            static const QStringList loginDetails{"pool.get_all_records", "session.get_is_local_superuser",
                "session.get_subject", "session.get_auth_user_sid", "session.get_rbac_permissions"};
            Reply reply = Close;
            QJsonValue handled;
            const bool isHandled = this->m_handler && this->m_handler(request.value("method").toString(), request.value("params").toArray(), handled);
            if (isHandled && handled.toObject().contains("cut_off"))
            {
                socket.abort();
                return;
            }
            if (isHandled)
                reply = Close;
            else if (!loginDetails.contains(request.value("method").toString()))
                reply = this->m_replies.value(this->m_requests.fetchAndAddOrdered(1), Close);
            QByteArray body = QJsonDocument(QJsonObject{{"jsonrpc", "2.0"}, {"id", request.value("id")},
                                                       {"result", QJsonValue(QJsonValue::Null)}}).toJson(QJsonDocument::Compact);
            if (!this->m_permissions.isEmpty() && loginDetails.contains(request.value("method").toString()))
            {
                const QString method = request.value("method").toString();
                QJsonValue result = QString("OpaqueRef:NULL");
                if (method == "session.get_is_local_superuser")
                    result = false;
                else if (method == "session.get_rbac_permissions")
                    result = this->m_permissions;
                else if (method == "pool.get_all_records")
                    result = QJsonObject();
                body = QJsonDocument(QJsonObject{{"jsonrpc", "2.0"}, {"id", request.value("id")},
                    {"result", result}}).toJson(QJsonDocument::Compact);
            }
            if (isHandled)
                body = QJsonDocument(QJsonObject{{"jsonrpc", "2.0"}, {"id", request.value("id")},
                    {"result", handled}}).toJson(QJsonDocument::Compact);
            if (isHandled && handled.toObject().contains("api_error"))
            {
                QJsonArray data = handled.toObject().value("api_error").toArray();
                const QJsonValue message = data.takeAt(0);
                body = QJsonDocument(QJsonObject{{"jsonrpc", "2.0"}, {"id", request.value("id")},
                    {"error", QJsonObject{{"code", 1}, {"message", message}, {"data", data}}}}).toJson(QJsonDocument::Compact);
            }
            if (reply == Malformed)
                body = "not JSON";
            if (reply == Login)
                body = QJsonDocument(QJsonObject{{"jsonrpc", "2.0"}, {"id", request.value("id")},
                    {"result", "OpaqueRef:test-session"}}).toJson(QJsonDocument::Compact);
            if (reply == DiskDevices || reply == EmptyDevices || reply == BootDevice ||
                reply == CreatedVDI || reply == CreatedVBD || reply == RunningVM || reply == PlugAllowed)
            {
                QJsonValue result;
                if (reply == DiskDevices)
                    result = QJsonArray{"1", "2", "4"};
                else if (reply == EmptyDevices)
                    result = QJsonArray();
                else if (reply == BootDevice)
                    result = QJsonArray{"0", "1", "4"};
                else if (reply == CreatedVDI)
                    result = QString("OpaqueRef:new-vdi");
                else if (reply == CreatedVBD)
                    result = QString("OpaqueRef:new-vbd");
                else if (reply == PlugAllowed)
                    result = QJsonArray{"plug"};
                else
                    result = QJsonObject{{"power_state", "Running"}};
                body = QJsonDocument(QJsonObject{{"jsonrpc", "2.0"}, {"id", request.value("id")},
                    {"result", result}}).toJson(QJsonDocument::Compact);
            }
            if (reply == AgilityFailure)
                body = QJsonDocument(QJsonObject{{"jsonrpc", "2.0"}, {"id", request.value("id")},
                    {"error", QJsonObject{{"code", 1}, {"message", "HA_CONSTRAINT_VIOLATION_SR_NOT_SHARED"},
                                         {"data", QJsonArray{"OpaqueRef:test-sr"}}}}}).toJson(QJsonDocument::Compact);
            if (reply == PermissionFailure)
                body = QJsonDocument(QJsonObject{{"jsonrpc", "2.0"}, {"id", request.value("id")},
                    {"error", QJsonObject{{"code", 1}, {"message", "RBAC_PERMISSION_DENIED"},
                                         {"data", QJsonArray{"VM.assert_agile", "Permission denied"}}}}}).toJson(QJsonDocument::Compact);
            if (reply == ApiFailure)
                body = QJsonDocument(QJsonObject{{"jsonrpc", "2.0"}, {"id", request.value("id")},
                    {"error", QJsonObject{{"code", 1}, {"message", "HOST_NOT_ENOUGH_FREE_MEMORY"},
                                         {"data", QJsonArray{"1024", "512"}}}}}).toJson(QJsonDocument::Compact);

            QByteArray response = reply == HttpError ? "HTTP/1.1 503 Unavailable\r\n" : "HTTP/1.1 200 OK\r\n";
            response += (reply == PeerClose || reply == ApiFailure || this->m_keepAlive) ? "Connection: keep-alive\r\n" : "Connection: close\r\n";
            if (reply == Chunked)
            {
                response += "Transfer-Encoding: chunked\r\n\r\n";
                response += QByteArray::number(body.size(), 16) + "\r\n" + body + "\r\n0\r\n\r\n";
            } else
            {
                response += "Content-Length: " + QByteArray::number(body.size() + (reply == Truncated ? 20 : 0));
                response += "\r\n\r\n" + body;
            }
            socket.write(response);
            while (socket.bytesToWrite() > 0 || socket.encryptedBytesToWrite() > 0)
            {
                if (!socket.waitForBytesWritten(2000))
                    break;
            }
            if (reply != ApiFailure && !this->m_keepAlive)
            {
                socket.disconnectFromHost();
                if (socket.state() != QAbstractSocket::UnconnectedState)
                    socket.waitForDisconnected(2000);
                break;
            }
        }
    }

    QVector<Reply> m_replies;
    QJsonArray m_permissions;
    Handler m_handler;
    bool m_keepAlive = false;
    QSslCertificate m_certificate;
    QSslKey m_key;
    QSemaphore m_ready;
    mutable QMutex m_recordsMutex;
    QList<QJsonObject> m_records;
    QAtomicInt m_stop = 0;
    QAtomicInt m_port = 0;
    QAtomicInt m_requests = 0;
    QAtomicInt m_connections = 0;
};

// Takes file transfers like a real server: it answers before it reads the file. Transfers always go to
// port 443, so this has to be set as the application's HTTP proxy. One transfer after the other.
class UploadTestServer : public QThread
{
public:
    enum Mode { Accept, Refuse, Silent, BreakOff, Stall, Forbid, Redirect };
    // Forbid and Redirect are for downloads too

    UploadTestServer(const QString& certPath, const QString& keyPath, QVector<Mode> modes) : m_modes(std::move(modes))
    {
        qputenv("QT_SSL_USE_TEMPORARY_KEYCHAIN", "1");
        QFile cert(certPath), key(keyPath);
        if (cert.open(QIODevice::ReadOnly) && key.open(QIODevice::ReadOnly))
        {
            this->m_certificate = QSslCertificate(cert.readAll());
            this->m_key = QSslKey(key.readAll(), QSsl::Rsa);
        }
    }

    ~UploadTestServer() override
    {
        this->m_stop.storeRelease(1);
        this->wait();
    }

    int startListening()
    {
        if (this->m_certificate.isNull() || this->m_key.isNull())
            return 0;
        this->start();
        return this->m_ready.tryAcquire(1, 3000) ? this->m_port.loadAcquire() : 0;
    }

    //! What a GET request gets, whatever the mode
    void setDownload(const QByteArray& data) { this->m_download = data; }

    //! The server and the first line of each request
    QStringList requests() const
    {
        QMutexLocker locker(&this->m_mutex);
        return this->m_requests;
    }

    //! What came after the headers, one for each finished transfer
    QList<QByteArray> received() const
    {
        QMutexLocker locker(&this->m_mutex);
        return this->m_received;
    }

protected:
    void run() override
    {
        class Listener : public QTcpServer
        {
        public:
            QList<qintptr> waiting;
        protected:
            void incomingConnection(qintptr descriptor) override { this->waiting.append(descriptor); }
        } server;
        if (server.listen(QHostAddress::LocalHost, 0))
            this->m_port.storeRelease(server.serverPort());
        this->m_ready.release();

        int transfer = 0;
        while (server.isListening() && !this->m_stop.loadAcquire())
        {
            server.waitForNewConnection(100);
            while (!server.waiting.isEmpty())
                this->serve(server.waiting.takeFirst(), this->m_modes.value(transfer++, Refuse));
        }
    }

private:
    QByteArray readHeaders(QSslSocket& socket)
    {
        QByteArray headers;
        while (!headers.endsWith("\r\n\r\n") && !this->m_stop.loadAcquire() && socket.state() == QAbstractSocket::ConnectedState)
        {
            if (socket.bytesAvailable() > 0 || socket.waitForReadyRead(100))
                headers += socket.read(1);
        }
        return headers;
    }

    void serve(qintptr descriptor, Mode mode)
    {
        QSslSocket socket;
        socket.setLocalCertificate(this->m_certificate);
        socket.setPrivateKey(this->m_key);
        socket.setPeerVerifyMode(QSslSocket::VerifyNone);
        if (!socket.setSocketDescriptor(descriptor))
            return;
        const QByteArray proxyRequest = this->readHeaders(socket);
        if (!proxyRequest.startsWith("CONNECT "))
            return;
        socket.write("HTTP/1.1 200 OK\r\n\r\n");
        socket.waitForBytesWritten(2000);
        socket.startServerEncryption();
        if (!socket.isEncrypted() && !socket.waitForEncrypted(5000))
            return;

        qint64 length = 0;
        const QByteArray headers = this->readHeaders(socket);
        {
            QMutexLocker locker(&this->m_mutex);
            this->m_requests.append(QString::fromLatin1(proxyRequest.split(' ').value(1) + ' ' + headers.left(headers.indexOf('\r'))));
        }
        if (mode == Forbid || mode == Redirect)
        {
            socket.write(mode == Forbid ? QByteArray("HTTP/1.1 403 Forbidden\r\nConnection: close\r\n\r\n")
                                        : "HTTP/1.1 302 Found\r\nConnection: close\r\nLocation: https://127.0.0.2" + headers.split(' ').value(1) + "\r\n\r\n");
            while ((socket.bytesToWrite() > 0 || socket.encryptedBytesToWrite() > 0) && socket.waitForBytesWritten(2000)) {}
            socket.disconnectFromHost();
            if (socket.state() != QAbstractSocket::UnconnectedState)
                socket.waitForDisconnected(2000);
            return;
        }
        if (headers.startsWith("GET "))
        {
            socket.write("HTTP/1.1 200 OK\r\nConnection: close\r\n\r\n" + this->m_download);
            while ((socket.bytesToWrite() > 0 || socket.encryptedBytesToWrite() > 0) && socket.waitForBytesWritten(2000)) {}
            socket.disconnectFromHost();
            if (socket.state() != QAbstractSocket::UnconnectedState)
                socket.waitForDisconnected(2000);
            return;
        }
        for (const QByteArray& line : headers.split('\n'))
        {
            if (line.toLower().startsWith("content-length:"))
                length = line.mid(line.indexOf(':') + 1).trimmed().toLongLong();
        }
        if (mode == Refuse)
            socket.write("HTTP/1.1 403 Forbidden\r\nConnection: close\r\n\r\n");
        else if (mode != Silent)
            socket.write("HTTP/1.1 200 OK\r\nConnection: close\r\n\r\n");
        if (mode == BreakOff)
            length = 1024;
        socket.waitForBytesWritten(2000);
        QThread::msleep(500); // so that the answer has arrived long before the file is sent

        while (mode == Stall && !this->m_stop.loadAcquire())
            QThread::msleep(50);

        QByteArray data;
        while (data.size() < length && !this->m_stop.loadAcquire() && socket.state() == QAbstractSocket::ConnectedState)
        {
            if (socket.bytesAvailable() > 0 || socket.waitForReadyRead(100))
                data += socket.read(length - data.size());
            if (mode == Refuse)
                break;
        }
        {
            QMutexLocker locker(&this->m_mutex);
            this->m_received.append(data);
        }
        if (mode == BreakOff)
        {
            socket.abort();
            return;
        }
        socket.disconnectFromHost();
        if (socket.state() != QAbstractSocket::UnconnectedState)
            socket.waitForDisconnected(2000);
    }

    QVector<Mode> m_modes;
    QByteArray m_download;
    QSslCertificate m_certificate;
    QSslKey m_key;
    QSemaphore m_ready;
    mutable QMutex m_mutex;
    QList<QByteArray> m_received;
    QStringList m_requests;
    QAtomicInt m_stop = 0;
    QAtomicInt m_port = 0;
};

#endif
