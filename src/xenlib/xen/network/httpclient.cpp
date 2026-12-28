/*
 * Copyright (c) 2025, Petr Bena <petr@bena.rocks>
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#include "httpclient.h"
#include <QFile>
#include <QFileInfo>
#include <QUrlQuery>
#include <QSslConfiguration>
#include "certificatemanager.h"
#include <QEventLoop>
#include <QTimer>
#include <QDateTime>
#include <QElapsedTimer>
#include <QDebug>
#include <QNetworkProxy>
#include <QNetworkProxyFactory>
#include <cerrno>

HttpClient::HttpClient(QObject* parent) : QObject(parent)
{
}

HttpClient::~HttpClient()
{
}

QUrl HttpClient::buildUri(const QString& hostname,
                          const QString& path,
                          const QMap<QString, QString>& queryParams)
{
    QUrl url;
    url.setScheme("https");
    url.setHost(hostname);
    url.setPort(443);
    url.setPath(path);

    QUrlQuery query;
    for (auto it = queryParams.constBegin(); it != queryParams.constEnd(); ++it)
    {
        if (!it.value().isEmpty())
            query.addQueryItem(it.key(), it.value());
    }
    
    url.setQuery(query);
    return url;
}

bool HttpClient::connectToHost(const QUrl& url, QSslSocket*& socket)
{
    socket = new QSslSocket(this);

    // Respect app-wide proxy settings (SettingsManager::ApplyProxySettings). The system's can depend on the host,
    // so the socket looks them up itself.
    const QNetworkProxy appProxy = QNetworkProxy::applicationProxy();
    if (appProxy.type() != QNetworkProxy::NoProxy && !QNetworkProxyFactory::usesSystemConfiguration())
        socket->setProxy(appProxy);
    
    // Qt verifies the server certificate; any errors go through the trust check
    // (C# SSL.ValidateServerCertificate) and are ignored only if it accepts them.
    // Runs inside waitForEncrypted() on this thread.
    bool certificateRejected = false;
    const QString host = url.host();
    QObject::connect(socket, QOverload<const QList<QSslError>&>::of(&QSslSocket::sslErrors), socket,
                     [socket, host, &certificateRejected](const QList<QSslError>& errors)
    {
        if (XenCertificateManager::instance()->ValidateServerCertificate(socket->peerCertificate(), errors, host))
            socket->ignoreSslErrors();
        else
            certificateRejected = true;
    }, Qt::DirectConnection);

    // Connect to host
    socket->connectToHostEncrypted(host, url.port(443));
    
    const bool encrypted = socket->waitForEncrypted(30000);
    QObject::disconnect(socket, QOverload<const QList<QSslError>&>::of(&QSslSocket::sslErrors), nullptr, nullptr);
    if (!encrypted)
    {
        this->lastError_ = certificateRejected
            ? QString("The security certificate of %1 was not accepted").arg(host)
            : QString("Failed to establish SSL connection: %1").arg(socket->errorString());
        delete socket;
        socket = nullptr;
        return false;
    }

    return true;
}

bool HttpClient::sendHttpHeaders(QSslSocket* socket, const QStringList& headers)
{
    for (const QString& header : headers)
    {
        QString line = header + "\r\n";
        qint64 bytesWritten = socket->write(line.toLatin1());
        if (bytesWritten < 0)
        {
            qWarning() << "HttpClient: Failed to queue HTTP header"
                       << "state" << socket->state()
                       << "encrypted" << socket->isEncrypted()
                       << "socketError" << socket->error()
                       << "errorString" << socket->errorString();
            return false;
        }
    }

    qint64 bytesWritten = socket->write("\r\n");
    if (bytesWritten < 0)
    {
        qWarning() << "HttpClient: Failed to queue HTTP header terminator"
                   << "state" << socket->state()
                   << "encrypted" << socket->isEncrypted()
                   << "socketError" << socket->error()
                   << "errorString" << socket->errorString();
        return false;
    }

    socket->flush();
    return true;
}

void HttpClient::waitForActivity(QSslSocket* socket)
{
    // Not with the socket's waitFor... functions: behind an HTTP proxy they close the connection when the time is up
    QEventLoop loop;
    QObject::connect(socket, &QSslSocket::readyRead, &loop, &QEventLoop::quit);
    for (const QTcpSocket* inner : socket->findChildren<QTcpSocket*>())
        QObject::connect(inner, &QTcpSocket::bytesWritten, &loop, &QEventLoop::quit);
    QObject::connect(socket, &QSslSocket::stateChanged, &loop, &QEventLoop::quit);
    QTimer::singleShot(WAIT_SLICE_MS, &loop, &QEventLoop::quit);
    loop.exec();
}

bool HttpClient::readResponseLine(QSslSocket* socket, QByteArray& line, const CancelCallback& cancelCallback)
{
    QElapsedTimer timer;
    timer.start();
    while (!socket->canReadLine())
    {
        if (cancelCallback && cancelCallback())
        {
            this->lastError_ = "Operation cancelled by user";
            return false;
        }

        if (socket->state() != QAbstractSocket::ConnectedState)
        {
            this->lastError_ = QString("Connection closed while waiting for HTTP response: %1").arg(socket->errorString());
            return false;
        }

        if (timer.elapsed() >= HTTP_TIMEOUT_MS)
        {
            this->lastError_ = "Timeout waiting for HTTP response";
            return false;
        }

        waitForActivity(socket);
    }

    line = socket->readLine();
    return true;
}

bool HttpClient::readHttpResponse(QSslSocket* socket, const CancelCallback& cancelCallback, QString& location)
{
    location.clear();

    // Read status line
    QByteArray statusLine;
    if (!this->readResponseLine(socket, statusLine, cancelCallback))
        return false;
    QString statusStr = QString::fromLatin1(statusLine).trimmed();
    
    qDebug() << "HTTP response:" << statusStr;
    
    // Read headers
    QByteArray line;
    do
    {
        if (!this->readResponseLine(socket, line, cancelCallback))
            return false;
        line = line.trimmed();
        if (line.toLower().startsWith("location:"))
            location = QString::fromLatin1(line.mid(line.indexOf(':') + 1)).trimmed(); // Not logged: it contains the session
        else if (!line.isEmpty())
            qDebug() << "  Header:" << QString::fromLatin1(line);
    } while (!line.isEmpty());

    // Parse status code
    QStringList parts = statusStr.split(' ');
    if (parts.size() < 2)
    {
        this->lastError_ = QString("Invalid HTTP response: %1").arg(statusStr);
        return false;
    }

    int statusCode = parts[1].toInt();
    if (statusCode != 302)
        location.clear();
    if (statusCode != 200)
    {
        this->lastError_ = QString("HTTP error %1: %2").arg(statusCode).arg(statusStr);
        return false;
    }

    return true;
}

QSslSocket* HttpClient::sendRequest(const QString& method, QUrl url, const QStringList& moreHeaders, const CancelCallback& cancelCallback)
{
    for (int redirects = 0; ; ++redirects)
    {
        qDebug() << "HTTP" << method << url.toString(QUrl::RemoveQuery); // The query contains the session

        QSslSocket* socket = nullptr;
        if (!this->connectToHost(url, socket))
            return nullptr;

        QStringList headers;
        headers << QString("%1 %2?%3 HTTP/1.1").arg(method, url.path(QUrl::FullyEncoded), url.query(QUrl::FullyEncoded));
        headers << QString("Host: %1").arg(url.host());
        headers << moreHeaders;
        headers << "Connection: close";

        QString location;
        if (!this->sendHttpHeaders(socket, headers))
            this->lastError_ = "Failed to send HTTP headers";
        else if (this->readHttpResponse(socket, cancelCallback, location))
        {
            this->accepted_ = true;
            return socket;
        }
        delete socket;
        if (location.isEmpty())
            return nullptr;

        // Only some servers of a pool can reach a local storage; the others tell which one to ask (C# HTTP.ReadHttpHeaders)
        url = url.resolved(QUrl(location));
        if (redirects == MAX_REDIRECTS || url.scheme() != "https" || url.host().isEmpty())
        {
            this->lastError_ = QString("The server redirected the request to an address that can't be used");
            return nullptr;
        }
    }
}

qint64 HttpClient::unsentBytes(QSslSocket* socket)
{
    // bytesToWrite() leaves out what is encrypted already, but still has to be sent. That is in a socket
    // inside this one; an HTTP proxy adds another one with a buffer of its own.
    qint64 bytes = socket->bytesToWrite();
    for (const QTcpSocket* inner : socket->findChildren<QTcpSocket*>())
        bytes += inner->bytesToWrite();
    return bytes;
}

bool HttpClient::waitForWriteBuffer(QSslSocket* socket,
                                    qint64 targetBytes,
                                    CancelCallback cancelCallback)
{
    QElapsedTimer stalledTimer;
    stalledTimer.start();
    qint64 previousBytesToWrite = unsentBytes(socket);

    while (unsentBytes(socket) > targetBytes)
    {
        if (cancelCallback && cancelCallback())
        {
            this->lastError_ = "Operation cancelled by user";
            return false;
        }

        if (socket->state() != QAbstractSocket::ConnectedState)
        {
            this->lastError_ = QString("Connection closed while sending data: %1")
                                   .arg(socket->errorString());
            return false;
        }

        waitForActivity(socket);

        const qint64 bytesToWrite = unsentBytes(socket);
        if (bytesToWrite < previousBytesToWrite)
        {
            previousBytesToWrite = bytesToWrite;
            stalledTimer.restart();
            continue;
        }

        if (stalledTimer.elapsed() >= HTTP_TIMEOUT_MS)
        {
            this->lastError_ = QString("Timeout sending data: %1").arg(socket->errorString());
            return false;
        }
    }

    return true;
}

qint64 HttpClient::copyStream(QIODevice* source, QIODevice* dest,
                              qint64 totalSize,
                              ProgressCallback progressCallback,
                              DataCopiedCallback dataCopiedCallback,
                              CancelCallback cancelCallback)
{
    qint64 bytesTransferred = 0;
    QByteArray buffer(BUFFER_SIZE, Qt::Uninitialized);
    QDateTime lastUpdate = QDateTime::currentDateTime();
    QSslSocket* destSocket = qobject_cast<QSslSocket*>(dest);

    auto reportProgress = [&]() {
        if (progressCallback && totalSize > 0)
        {
            int percent = static_cast<int>((bytesTransferred * 100) / totalSize);
            progressCallback(percent);
        }

        if (dataCopiedCallback)
            dataCopiedCallback(bytesTransferred);
    };

    auto writeBytes = [&](qint64 bytesRead) -> bool {
        qint64 offset = 0;
        while (offset < bytesRead)
        {
            if (cancelCallback && cancelCallback())
            {
                this->lastError_ = "Operation cancelled by user";
                return false;
            }

            const qint64 bytesWritten = dest->write(buffer.constData() + offset,
                                                    bytesRead - offset);
            if (bytesWritten < 0)
            {
                // Detect disk-full on POSIX systems (mirrors C# ERROR_DISK_FULL check)
#ifdef Q_OS_UNIX
                if (errno == ENOSPC)
                {
                    this->isDiskFull_ = true;
                    this->lastError_ = "The target disk is full.";
                    return false;
                }
#endif
                // Generic write error — include the destination error where available
                QFile* destFile = qobject_cast<QFile*>(dest);
                this->lastError_ = destFile
                    ? QString("Failed to write data: %1").arg(destFile->errorString())
                    : destSocket
                        ? QString("Failed to write data: %1").arg(destSocket->errorString())
                        : QString("Failed to write data");
                return false;
            }

            if (bytesWritten == 0)
            {
                this->lastError_ = destSocket
                    ? QString("Socket accepted no data: %1").arg(destSocket->errorString())
                    : QString("Destination accepted no data");
                return false;
            }

            offset += bytesWritten;
            bytesTransferred += bytesWritten;

            if (destSocket &&
                unsentBytes(destSocket) >= WRITE_HIGH_WATER_MARK &&
                !this->waitForWriteBuffer(destSocket,
                                          WRITE_LOW_WATER_MARK,
                                          cancelCallback))
            {
                return false;
            }

            // Update progress every 500ms
            QDateTime now = QDateTime::currentDateTime();
            if (lastUpdate.msecsTo(now) > 500)
            {
                reportProgress();
                lastUpdate = now;
            }
        }

        return true;
    };

    QAbstractSocket* sourceSocket = qobject_cast<QAbstractSocket*>(source);
    if (sourceSocket)
    {
        while (sourceSocket->state() == QAbstractSocket::ConnectedState ||
               sourceSocket->bytesAvailable() > 0)
        {
            // Check for cancellation
            if (cancelCallback && cancelCallback())
            {
                this->lastError_ = "Operation cancelled by user";
                return -1;
            }

            if (sourceSocket->bytesAvailable() <= 0)
            {
                if (!sourceSocket->waitForReadyRead(HTTP_TIMEOUT_MS))
                {
                    if (sourceSocket->bytesAvailable() > 0)
                        continue;

                    if (sourceSocket->state() == QAbstractSocket::UnconnectedState ||
                        sourceSocket->error() == QAbstractSocket::RemoteHostClosedError)
                    {
                        break;
                    }

                    this->lastError_ = QString("Timeout waiting for data: %1").arg(sourceSocket->errorString());
                    return -1;
                }
            }

            while (sourceSocket->bytesAvailable() > 0)
            {
                qint64 bytesRead = sourceSocket->read(buffer.data(), buffer.size());
                if (bytesRead < 0)
                {
                    this->lastError_ = QString("Failed to read data: %1").arg(sourceSocket->errorString());
                    return -1;
                }

                if (bytesRead == 0)
                    break;

                if (!writeBytes(bytesRead))
                    return -1;
            }
        }
    } else
    {
        while (!source->atEnd())
        {
            // Check for cancellation
            if (cancelCallback && cancelCallback())
            {
                this->lastError_ = "Operation cancelled by user";
                return -1;
            }

            qint64 bytesRead = source->read(buffer.data(), buffer.size());
            if (bytesRead <= 0)
                break;

            if (!writeBytes(bytesRead))
                return -1;
        }
    }

    // Final progress update
    reportProgress();

    return bytesTransferred;
}

bool HttpClient::putFile(const QString& localFilePath,
                         const QString& hostname,
                         const QString& remotePath,
                         const QMap<QString, QString>& queryParams,
                         ProgressCallback progressCallback,
                         CancelCallback cancelCallback)
{
    this->accepted_ = false;

    // Open local file
    QFile file(localFilePath);
    if (!file.open(QIODevice::ReadOnly))
    {
        this->lastError_ = QString("Failed to open file: %1").arg(file.errorString());
        emit this->error(this->lastError_);
        return false;
    }

    qint64 fileSize = file.size();
    QUrl url = buildUri(hostname, remotePath, queryParams);

    // The server answers before it reads the file (C# HTTP.DoHttp also reads the answer first). Whether it
    // could use the file is up to its task.
    QSslSocket* socket = this->sendRequest("PUT", url, {QString("Content-Length: %1").arg(fileSize)}, cancelCallback);
    if (!socket)
    {
        emit this->error(this->lastError_);
        file.close();
        return false;
    }

    // Upload file content
    qint64 bytesTransferred = this->copyStream(&file, socket, fileSize,
                                               progressCallback, nullptr, cancelCallback);
    
    file.close();

    if (bytesTransferred < 0)
    {
        emit this->error(this->lastError_);
        delete socket;
        return false;
    }

    socket->flush();
    if (!this->waitForWriteBuffer(socket, 0, cancelCallback))
    {
        emit this->error(this->lastError_);
        delete socket;
        return false;
    }

    socket->disconnectFromHost();
    if (socket->state() != QAbstractSocket::UnconnectedState)
        socket->waitForDisconnected(5000);

    delete socket;
    return true;
}

bool HttpClient::getFile(const QString& hostname,
                         const QString& remotePath,
                         const QMap<QString, QString>& queryParams,
                         const QString& localFilePath,
                         DataCopiedCallback dataCopiedCallback,
                         CancelCallback cancelCallback)
{
    this->isDiskFull_ = false;   // Reset per-call flags before each download
    this->accepted_ = false;
    QUrl url = buildUri(hostname, remotePath, queryParams);

    QSslSocket* socket = this->sendRequest("GET", url, {}, cancelCallback);
    if (!socket)
    {
        emit this->error(this->lastError_);
        return false;
    }

    // Create temporary file
    QString tmpFile = localFilePath + ".tmp";
    QFile file(tmpFile);
    if (!file.open(QIODevice::WriteOnly))
    {
        this->lastError_ = QString("Failed to create file: %1").arg(file.errorString());
        emit this->error(this->lastError_);
        delete socket;
        return false;
    }

    // Download file content
    qint64 bytesTransferred = this->copyStream(socket, &file, 0,
                                               nullptr, dataCopiedCallback, cancelCallback);
    
    file.flush();
    file.close();

    socket->disconnectFromHost();
    if (socket->state() != QAbstractSocket::UnconnectedState)
        socket->waitForDisconnected(5000);
    
    delete socket;

    if (bytesTransferred < 0)
    {
        QFile::remove(tmpFile);
        emit this->error(this->lastError_);
        return false;
    }

    // Rename temp file to final name
    if (QFile::exists(localFilePath))
        QFile::remove(localFilePath);
    
    if (!QFile::rename(tmpFile, localFilePath))
    {
        this->lastError_ = "Failed to rename temporary file";
        QFile::remove(tmpFile);
        emit this->error(this->lastError_);
        return false;
    }

    return true;
}
