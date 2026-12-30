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

#include "connection.h"
#include "connectionworker.h"
#include "connecttask.h"
#include "../api.h"
#include "../eventpoller.h"
#include "../failure.h"
#include "../../utils/misc.h"
#include "../session.h"
#include "../../xencache.h"
#include "../pool.h"
#include "../host.h"
#include "connectionsmanager.h"
#include "metricupdater.h"
#include "../asyncoperation.h"
#include "../../operations/operationmanager.h"
#include <QtCore/QMutex>
#include <QtCore/QMutexLocker>
#include <QtCore/QScopeGuard>
#include <QtCore/QSemaphore>

 
#include <QtCore/QQueue>
#include <QtCore/QPointer>
#include <QtCore/QSharedPointer>
#include <QtCore/QCoreApplication>
#include <QtCore/QDebug>
#include <QtCore/QDateTime>
#include <QtCore/QElapsedTimer>
#include <QtCore/QEventLoop>
#include <QtCore/QThread>
#include <QtCore/QTimer>
#include <QtCore/QStringList>

using namespace XenAPI;

namespace
{
    QMutex exitMutex;
    QList<QPointer<QThread>> threadsToWaitFor;

    // What a thread uses, down to Qt's logging, is destroyed when the process exits
    void waitForThreads()
    {
        const int timeoutMs = 5000;
        QElapsedTimer timer;
        timer.start();
        QMutexLocker locker(&exitMutex);
        for (const QPointer<QThread>& thread : std::as_const(threadsToWaitFor))
        {
            if (thread)
                thread->wait(static_cast<unsigned long>(qMax<qint64>(0, timeoutMs - timer.elapsed())));
        }
        threadsToWaitFor.clear();
    }

    //! For threads that go on for a moment after their connection was ended
    void waitForAtExit(QThread* thread)
    {
        QMutexLocker locker(&exitMutex);
        static bool registered = false;
        if (!registered)
            qAddPostRoutine(waitForThreads);
        registered = true;
        threadsToWaitFor.removeAll(QPointer<QThread>());
        threadsToWaitFor.append(thread);
    }

    struct ClaimedPool
    {
        QString Ref;
        QString CoordinatorAddress;
        QString Name;
    };

    // The pools of all connections. Several may be connecting at the same time.
    QMutex claimedPoolsMutex;
    QHash<XenConnection*, ClaimedPool> claimedPools;

    void releasePool(XenConnection* connection)
    {
        QMutexLocker locker(&claimedPoolsMutex);
        claimedPools.remove(connection);
    }

    const int kReconnectHostTimeoutMs = 120 * 1000;
    const int kReconnectShortTimeoutMs = 5 * 1000;
    const int kSearchNewCoordinatorTimeoutMs = 60 * 1000;
    const int kSearchNextSupporterTimeoutMs = 15 * 1000;
    const int kSearchNewCoordinatorStopAfterMs = 6 * 60 * 1000;

    QString valueForKeys(const QVariantMap& map, std::initializer_list<const char*> keys)
    {
        for (const char* key : keys)
        {
            const QString value = map.value(QString::fromLatin1(key)).toString();
            if (!value.isEmpty())
                return value;
        }
        return QString();
    }
}

class XenConnection::Private
{
    public:
        bool connected = false;
        QString host;
        int port = 443;
        QString username;
        QString password;
        QString sessionId;

        Xen::ConnectionWorker* worker = nullptr;

        // Session association
        Session* session = nullptr;

        // Cache (each connection owns its own cache, matching C# architecture)
        XenCache* cache = nullptr;
        MetricUpdater* metricUpdater = nullptr;

        // Pool member tracking for failover
        QStringList poolMembers;
        int poolMemberIndex = 0;
        mutable QMutex poolMembersMutex;

        // Coordinator tracking for failover
        QString lastCoordinatorHostname;
        QString lastConnectionFullName;
        bool findingNewCoordinator = false;
        QDateTime findingNewCoordinatorStartedAt;

        // Failover state
        bool expectDisruption = false;
        bool coordinatorMayChange = false;
        qint64 serverTimeOffsetSeconds = 0;

        // C#-style connection flow scaffolding
        // Shared with the connect thread, which may still be busy with a task that was ended meanwhile
        QSharedPointer<ConnectTask> connectTask;
        bool saveDisconnected = false;
        bool expectPasswordIsCorrect = true;
        bool suppressErrors = false;
        bool preventResettingPasswordPrompt = false;
        bool fromDialog = false;
        bool cacheIsPopulated = false;
        PasswordPrompt promptForNewPassword;
        QStringList lastFailureDescription;

        QThread* connectThread = nullptr;
        QSharedPointer<QSemaphore> connectThreadEnded; // Of the newest thread
        QThread* eventPollerThread = nullptr;
        EventPoller* eventPoller = nullptr;
        QString eventToken;

        QQueue<QVariantMap> eventQueue;
        QMutex eventQueueMutex;
        QTimer* cacheUpdateTimer = nullptr;
        bool cacheUpdaterRunning = false;
        bool updatesWaiting = false;

        QTimer* reconnectionTimer = nullptr;

        mutable QMutex waitForCacheMutex;
        mutable QWaitCondition waitForCacheCondition;
};

XenConnection::XenConnection(QObject* parent) : QObject(parent), d(new Private)
{
    // Each connection owns its own cache (matching C# architecture)
    this->d->cache = new XenCache(this);
    this->d->metricUpdater = new MetricUpdater(this);

    // Listeners of XenObjectsUpdated go through the whole cache, so tell them once about a batch of
    // changes (C# does after each batch of events). The timer isn't restarted by further changes.
    QTimer* objectsUpdatedTimer = new QTimer(this);
    objectsUpdatedTimer->setSingleShot(true);
    objectsUpdatedTimer->setInterval(50);
    connect(objectsUpdatedTimer, &QTimer::timeout, this, &XenConnection::XenObjectsUpdated);

    auto cacheChanged = [this, objectsUpdatedTimer](XenObjectType type)
    {
        // Folders aren't objects of the server: they are made by a listener of XenObjectsUpdated
        if (type != XenObjectType::Folder && !objectsUpdatedTimer->isActive())
            objectsUpdatedTimer->start();
        QMutexLocker locker(&this->d->waitForCacheMutex);
        this->d->waitForCacheCondition.wakeAll();
    };

    connect(this->d->cache, &XenCache::itemChanged, this, [cacheChanged](XenConnection*, XenObjectType type, const QString&) { cacheChanged(type); });
    connect(this->d->cache, &XenCache::itemRemoved, this, [cacheChanged](XenConnection*, XenObjectType type, const QString&) { cacheChanged(type); });
    connect(this->d->cache, &XenCache::bulkUpdateComplete, this, [cacheChanged](XenObjectType type, int) { cacheChanged(type); });
    connect(this->d->cache, &XenCache::cacheCleared, this, [cacheChanged]() { cacheChanged(XenObjectType::Null); });
}

XenConnection::~XenConnection()
{
    if (this->d->connectTask)
        this->EndConnect(false, true);

    // The connect thread uses this object until it notices that its task was ended.
    // DeleteLaterWhenIdle() is there to avoid this wait.
    if (this->d->connectThread)
        Xen::ConnectionWorker::WaitForFinished(this->d->connectThread);

    releasePool(this);
    this->DisconnectTransport();
    delete this->d->cache;
    delete this->d;
}

bool XenConnection::ConnectToHost(const QString& host, int port, const QString& username, const QString& password)
{
    qDebug() << "XenConnection: Connecting to" << host << ":" << port;

    // Disconnect any existing connection
    if (this->IsConnected())
        this->DisconnectTransport();

    this->d->host = host;
    this->d->port = port;

    // Store credentials for later login
    this->d->username = username;
    this->d->password = password;

    // Create worker thread with our certificate manager (no credentials - login happens separately)
    this->d->worker = new Xen::ConnectionWorker(host, port, this);

    // Connect worker signals
    connect(this->d->worker, &Xen::ConnectionWorker::ConnectionProgress, this, &XenConnection::onWorkerProgress);
    connect(this->d->worker, &Xen::ConnectionWorker::ConnectionEstablished, this, &XenConnection::onWorkerEstablished);
    connect(this->d->worker, &Xen::ConnectionWorker::TransportStateChanged, this, [this](bool connected) {
        this->d->connected = connected;
    });
    connect(this->d->worker, &Xen::ConnectionWorker::ConnectionFailed, this, &XenConnection::onWorkerFailed);
    connect(this->d->worker, &Xen::ConnectionWorker::CacheDataReceived, this, &XenConnection::onWorkerCacheData);
    connect(this->d->worker, &Xen::ConnectionWorker::WorkerFinished, this, &XenConnection::onWorkerFinished);
    connect(this->d->worker, &Xen::ConnectionWorker::ApiResponse, this, &XenConnection::onWorkerApiResponse);

    // Start worker thread
    this->d->worker->start();

    return true;
}

void XenConnection::DeleteLaterWhenIdle()
{
    if (this->d->connectThread && this->d->connectThread->isRunning())
        connect(this->d->connectThread, &QThread::finished, this, &QObject::deleteLater);
    else
        this->deleteLater();
}

bool XenConnection::WaitForTransport(const std::function<bool()>& cancelled)
{
    if (this->d->connected)
        return true;

    // The worker has the time limit, and it doesn't count the time the user needs to look at a certificate
    QEventLoop loop;
    QTimer timer;
    connect(&timer, &QTimer::timeout, &loop, [this, &loop, &cancelled]()
    {
        if (!this->d->worker || this->d->worker->isFinished() || (cancelled && cancelled()))
            loop.quit();
    });
    connect(this, &XenConnection::Connected, &loop, &QEventLoop::quit);
    connect(this, &XenConnection::Error, &loop, &QEventLoop::quit);
    timer.start(100);
    loop.exec();
    return this->IsTransportConnected();
}

void XenConnection::DisconnectTransport()
{
    qDebug() << "XenConnection: Disconnecting" << this->d->host;

    // Stop worker thread
    if (this->d->worker)
    {
        this->d->worker->RequestStop();
        this->d->worker->wait(5000); // Wait up to 5 seconds
        if (this->d->worker)
        {
            this->d->worker->deleteLater();
            this->d->worker = nullptr;
        }
    }

    // Update state
    if (this->d->connected)
    {
        this->d->connected = false;
        this->d->sessionId.clear();
        emit this->Disconnected();
    }
}

QString XenConnection::GetHostname() const
{
    return this->d->host;
}

QString XenConnection::GetName() const
{
    XenCache* cache = this->GetCache();
    QSharedPointer<Pool> pool = cache ? cache->GetPoolOfOne() : QSharedPointer<Pool>();
    const QString poolName = pool ? pool->GetName() : QString();
    return !poolName.isEmpty() ? poolName : this->GetHostname();
}

QString XenConnection::ConnectedElsewhere(const QString& hostname)
{
    for (XenConnection* connection : Xen::ConnectionsManager::instance()->GetAllConnections())
    {
        XenCache* cache = connection ? connection->GetCache() : nullptr;
        QSharedPointer<Pool> pool = cache ? cache->GetPoolOfOne() : QSharedPointer<Pool>();
        if (!pool)
            continue;

        QSharedPointer<Host> coordinator = cache->ResolveObject<Host>(XenObjectType::Host, pool->GetMasterHostRef());
        if (coordinator && coordinator->GetAddress() == hostname)
            return pool->GetName();
    }
    return QString();
}

int XenConnection::GetPort() const
{
    return this->d->port;
}

QString XenConnection::GetUsername() const
{
    return this->d->username;
}

QString XenConnection::GetPassword() const
{
    return this->d->password;
}

QString XenConnection::GetSessionId() const
{
    return this->d->sessionId;
}

void XenConnection::SetHostname(const QString& hostname)
{
    this->d->host = hostname;
}

void XenConnection::SetPort(int port)
{
    this->d->port = port;
}

void XenConnection::SetUsername(const QString& username)
{
    this->d->username = username;
}

void XenConnection::SetPassword(const QString& password)
{
    this->d->password = password;
}

Session* XenConnection::GetNewSession(const QString& hostname,
                                         int port,
                                         const QString& username,
                                         const QString& password,
                                         bool isElevated,
                                         const PasswordPrompt& promptForNewPassword,
                                         QString* outError,
                                         QString* redirectHostname,
                                         const std::function<bool()>& cancelled,
                                         bool* userCancelled)
{
    static const int kMaxAttempts = 3;
    static const int kDelayMs = 250;

    QString currentUsername = username;
    QString currentPassword = password;

    for (int attempt = 0; attempt < kMaxAttempts && !(cancelled && cancelled()); ++attempt)
    {
        // Each attempt reports its own failure; a transport failure mustn't leave the previous
        // attempt's xapi error behind for XenConnectionUI to show
        this->d->lastFailureDescription.clear();

        // This method can run on a worker thread; avoid parenting to `this`
        // (which lives on another thread) to prevent cross-thread QObject warnings.
        XenConnection* newConn = new XenConnection(nullptr);

        if (!newConn->ConnectToHost(hostname, port, currentUsername, currentPassword))
        {
            if (outError)
                *outError = "Failed to initiate connection";
            delete newConn;
            QThread::msleep(kDelayMs);
            continue;
        }

        if (!newConn->WaitForTransport(cancelled))
        {
            if (newConn->d->worker && newConn->d->worker->IsCertificateRejected())
            {
                // C# WebExceptionStatus.TrustFailure: asking again would only annoy
                if (outError)
                    *outError = tr("The security certificate of %1 was not accepted").arg(hostname);
                if (userCancelled)
                    *userCancelled = true;
                delete newConn;
                return nullptr;
            }

            if (outError)
                *outError = "Failed to establish transport connection";
            delete newConn;
            QThread::msleep(kDelayMs);
            continue;
        }

        Session* session = new Session(newConn, newConn);
        newConn->SetSession(session);

        QString redirectHost;
        QObject::connect(session, &Session::needsRedirectToMaster, session, [&redirectHost](const QString& host)
                         {
                             redirectHost = host;
                         });

        if (session->Login(currentUsername, currentPassword))
        {
            // When external owner destroys Session, delete newConn as well.
            QObject::connect(session, &QObject::destroyed, newConn, &QObject::deleteLater);
            this->d->lastFailureDescription.clear();
            return session;
        }

        if (!redirectHost.isEmpty())
        {
            if (redirectHostname)
                *redirectHostname = redirectHost;
            if (outError)
                *outError = QString("HOST_IS_SLAVE:%1").arg(redirectHost);
            this->d->lastFailureDescription = QStringList()
                << Failure::HOST_IS_SLAVE << redirectHost;
            delete newConn;
            return nullptr;
        }

        const QString lastError = session->GetLastError();
        const QStringList failure = session->GetLastErrorDescription();
        const QString code = failure.value(0);
        if (code == Failure::SESSION_AUTHENTICATION_FAILED && !isElevated && promptForNewPassword
            && !(cancelled && cancelled())) // The dialog that asks may be gone
        {
            if (promptForNewPassword(&currentUsername, &currentPassword))
            {
                this->d->username = currentUsername;
                this->d->password = currentPassword;
                attempt = -1;
                delete newConn;
                continue;
            }

            if (outError)
                *outError = "Authentication cancelled";
            if (userCancelled)
                *userCancelled = true;
            delete newConn;
            return nullptr;
        }

        if (outError)
            *outError = lastError.isEmpty() ? "Authentication failed" : lastError;

        this->d->lastFailureDescription = failure;

        delete newConn;

        // Trying these again changes nothing, and wrong passwords may lock the account
        if (code == Failure::SESSION_AUTHENTICATION_FAILED || code == Failure::RBAC_PERMISSION_DENIED ||
            code == Failure::HOST_UNKNOWN_TO_MASTER)
            break;
        QThread::msleep(kDelayMs);
    }

    return nullptr;
}

void XenConnection::BeginConnect(bool initiateCoordinatorSearch, const PasswordPrompt& promptForNewPassword)
{
    if (this->d->connectTask)
        return;

    if (initiateCoordinatorSearch)
    {
        this->d->findingNewCoordinator = true;
        this->d->findingNewCoordinatorStartedAt = QDateTime::currentDateTimeUtc();
    }

    // C#: whatever announced a change of the coordinator is over once we connect again
    this->d->coordinatorMayChange = false;

    const QSharedPointer<ConnectTask> task(new ConnectTask(this->d->host, this->d->port));
    this->d->connectTask = task;
    this->d->promptForNewPassword = promptForNewPassword;
    this->d->cacheIsPopulated = false;
    emit this->ConnectionMessageChanged(QString("Attempting to connect to %1...").arg(this->d->host));

    // The thread of an attempt that was cancelled may still wait for the server
    const QSharedPointer<QSemaphore> previousEnded = this->d->connectThreadEnded;
    const QSharedPointer<QSemaphore> ended(new QSemaphore);
    this->d->connectThreadEnded = ended;

    QThread* thread = QThread::create([this, task, previousEnded, ended]() {
        const auto end = qScopeGuard([ended]() { ended->release(); });
        if (previousEnded)
            previousEnded->acquire();

        QString reason;
        QStringList description;
        try
        {
            if (this->connectWorkerThread(task, &reason))
                return;
            description = this->d->lastFailureDescription;
        } catch (const Failure& failure)
        {
            reason = failure.message();
            description = failure.errorDescription();
        } catch (const std::exception& error)
        {
            reason = QString::fromUtf8(error.what());
        }

        // Whoever ended the task has already cleaned up, and this object may be gone
        if (task->Cancelled)
            return;

        QMetaObject::invokeMethod(this, [this, task, reason, description]() {
            this->handleConnectFailure(task, reason, description);
        }, Qt::QueuedConnection);
    });
    this->d->connectThread = thread;

    connect(thread, &QThread::finished, this, [this, thread]() {
        // A new attempt may have replaced it by now
        if (this->d->connectThread == thread)
            this->d->connectThread = nullptr;
        thread->deleteLater();
    });

    waitForAtExit(thread);
    thread->start();
}

void XenConnection::logoutSession(Session* session, bool exiting)
{
    if (exiting)
    {
        session->LogoutWithoutDisconnect();
        session->deleteLater();
        return;
    }

    QPointer<Session> sessionPtr(session);
    QThread* logoutThread = QThread::create([sessionPtr]() {
        if (!sessionPtr)
            return;
        sessionPtr->LogoutWithoutDisconnect();
        QMetaObject::invokeMethod(sessionPtr, "deleteLater", Qt::QueuedConnection);
    });
    connect(logoutThread, &QThread::finished, logoutThread, &QObject::deleteLater);
    waitForAtExit(logoutThread);
    logoutThread->start();
}

void XenConnection::EndConnect(bool clearCache, bool exiting)
{
    Q_UNUSED(exiting);
    const QSharedPointer<ConnectTask> task = this->d->connectTask;
    this->d->connectTask.reset();

    emit this->BeforeConnectionEnd();

    const bool allowBlocking = QThread::currentThread() != this->thread();
    const Qt::ConnectionType stopConnectionType = allowBlocking
        ? Qt::BlockingQueuedConnection
        : Qt::QueuedConnection;

    if (task)
    {
        task->Cancelled = true;
        Session* session = task->Session;
        task->Session = nullptr;
        if (session)
            this->logoutSession(session, exiting);
    }
    releasePool(this);

    // This function may be entered simultaneously by signals from event thread, we need to ensure this is done atomically
    EventPoller *event_poller = this->d->eventPoller;
    this->d->eventPoller = nullptr;

    if (event_poller)
    {
        // What it still finds out is not about the next connection
        QObject::disconnect(event_poller, nullptr, this, nullptr);
        event_poller->Interrupt(); // It may wait for events for half a minute
        QMetaObject::invokeMethod(event_poller, [event_poller]() {
            event_poller->Stop();
            event_poller->Reset();
        }, stopConnectionType);
        event_poller->deleteLater(); // Before the thread ends, because nobody would do it afterwards
    }

    // It deletes itself
    if (this->d->eventPollerThread)
        this->d->eventPollerThread->quit();
    this->d->eventPollerThread = nullptr;

    if (this->d->connectThread && this->d->connectThread->isRunning())
    {
        this->d->connectThread->requestInterruption();
        this->d->connectThread->quit();
        if (allowBlocking)
            this->d->connectThread->wait(5000);
    }

    if (this->d->reconnectionTimer)
    {
        this->d->reconnectionTimer->stop();
    }

    QString poolName;
    bool haEnabled = false;
    QString coordinatorAddress;
    this->updatePoolMembersFromCache(&poolName, &haEnabled, &coordinatorAddress);

    if (clearCache)
    {
        emit this->ClearingCache();
        {
            QMutexLocker locker(&this->d->eventQueueMutex);
            this->d->eventQueue.clear();
            this->d->cacheUpdaterRunning = false;
            this->d->updatesWaiting = false;
        }
        if (this->d->cacheUpdateTimer)
            this->d->cacheUpdateTimer->stop();

        if (this->d->cache)
        {
            QMetaObject::invokeMethod(this->d->cache, [cache = this->d->cache]() {
                cache->Clear();
            }, Qt::QueuedConnection);
        }
    }

    this->d->cacheIsPopulated = false;
    if (!this->d->preventResettingPasswordPrompt)
        this->d->promptForNewPassword = PasswordPrompt();

    this->d->connected = false;

    emit this->ConnectionClosed();
    emit this->ConnectionStateChanged();
}

void XenConnection::Interrupt(AsyncOperation* initiator)
{
    // C# Interrupt: only a connected task is interrupted, then handled as a lost connection.
    // The handling owns timers and the cache, so it runs on this object's thread; the caller
    // (usually an operation's thread) waits for it, so it no longer sees itself connected.
    QPointer<AsyncOperation> spared(initiator);
    auto handle = [this, spared]()
    {
        if (!this->d->connectTask || !this->d->connectTask->Connected)
            return;
        this->d->connectTask->Cancelled = true;
        this->handleConnectionLostNewFlow(spared.data());
    };

    if (QThread::currentThread() == this->thread())
        handle();
    else
        QMetaObject::invokeMethod(this, handle, Qt::BlockingQueuedConnection);
}

void XenConnection::cancelOperations(AsyncOperation* except)
{
    for (OperationManager::OperationRecord* record : OperationManager::instance()->GetRecords())
    {
        AsyncOperation* operation = record ? record->operation.data() : nullptr;
        if (!operation || operation == except || operation->GetConnection() != this || operation->IsCompleted())
            continue;
        operation->Cancel();
    }
}

void XenConnection::onCacheUpdateTimer()
{
    QList<QVariantMap> events;
    {
        QMutexLocker locker(&this->d->eventQueueMutex);
        if (this->d->cacheUpdaterRunning)
        {
            this->d->updatesWaiting = true;
            return;
        }

        this->d->cacheUpdaterRunning = true;
        this->d->updatesWaiting = false;
        while (!this->d->eventQueue.isEmpty())
            events.append(this->d->eventQueue.dequeue());
    }

    for (const QVariantMap& eventData : events)
    {
        QString eventClass = valueForKeys(eventData, {"class_", "class"});
        QString operation = eventData.value("operation").toString();
        QString ref = valueForKeys(eventData, {"opaqueRef", "ref"});

        if (eventClass.isEmpty() || operation.isEmpty() || ref.isEmpty())
            continue;

        QString cacheType = eventClass.toLower();
        XenObjectType cacheTypeEnum = XenObject::TypeFromString(cacheType);

        if (cacheType == "message")
        {
            if (operation == "add" || operation == "mod")
            {
                QVariantMap snapshot = eventData.value("snapshot").toMap();
                if (!snapshot.isEmpty())
                {
                    snapshot["ref"] = ref;
                    snapshot["opaqueRef"] = ref;
                    emit this->MessageReceived(ref, snapshot);
                }
            } else if (operation == "del")
            {
                emit this->MessageRemoved(ref);
            }
        }

        if (operation == "del")
        {
            if (this->d->cache && cacheTypeEnum != XenObjectType::Null)
                this->d->cache->Remove(cacheTypeEnum, ref);
        } else if (operation == "add" || operation == "mod")
        {
            QVariantMap snapshot = eventData.value("snapshot").toMap();
            if (!snapshot.isEmpty())
            {
                snapshot["ref"] = ref;
                snapshot["opaqueRef"] = ref;
                if (this->d->cache && cacheTypeEnum != XenObjectType::Null)
                    this->d->cache->Update(cacheTypeEnum, ref, snapshot);
            } else
            {
                QVariantMap record = this->fetchObjectRecord(cacheType, ref);
                if (!record.isEmpty())
                {
                    record["ref"] = ref;
                    record["opaqueRef"] = ref;
                    if (this->d->cache && cacheTypeEnum != XenObjectType::Null)
                        this->d->cache->Update(cacheTypeEnum, ref, record);
                }
            }
        }
    }

    if (!this->d->cacheIsPopulated)
    {
        this->d->cacheIsPopulated = true;
        emit this->CachePopulated();
    }

    {
        QMutexLocker locker(&this->d->eventQueueMutex);
        this->d->cacheUpdaterRunning = false;
        if (this->d->updatesWaiting)
        {
            this->d->updatesWaiting = false;
            if (this->d->cacheUpdateTimer)
                this->d->cacheUpdateTimer->start(50);
        }
    }
}

QVariantMap XenConnection::fetchObjectRecord(const QString& cacheType, const QString& ref) const
{
    Session* session = this->GetSession();
    if (!session || ref.isEmpty() || cacheType.isEmpty())
        return QVariantMap();

    QString apiClass = cacheType.toLower();
    if (apiClass == "vm" || apiClass == "vbd" || apiClass == "vdi" ||
        apiClass == "vif" || apiClass == "sr" || apiClass == "pbd" ||
        apiClass == "pif")
    {
        apiClass = apiClass.toUpper();
    }

    XenRpcAPI api(session);
    QVariantList params;
    params.append(session->GetSessionID());
    params.append(ref);

    const QString methodName = QString("%1.get_record").arg(apiClass);
    QByteArray jsonRequest = api.BuildJsonRpcCall(methodName, params);
    QByteArray response;
    try
    {
        response = session->SendApiRequest(QString::fromUtf8(jsonRequest));
    } catch (const std::exception& error)
    {
        qWarning() << "Could not refresh cached object" << cacheType << ref << ':' << error.what();
        return QVariantMap();
    }
    if (response.isEmpty())
        return QVariantMap();

    QVariant parsed = api.ParseJsonRpcResponse(response);
    if (Misc::QVariantIsMap(parsed))
    {
        QVariantMap map = parsed.toMap();
        QVariant value = map.contains("Value") ? map.value("Value") : parsed;
        if (Misc::QVariantIsMap(value))
            return value.toMap();
    }

    return QVariantMap();
}

void XenConnection::onEventPollerEventReceived(const QVariantMap& eventData)
{
    {
        QMutexLocker locker(&this->d->eventQueueMutex);
        this->d->eventQueue.enqueue(eventData);
    }

    if (!this->d->cacheUpdateTimer)
    {
        this->d->cacheUpdateTimer = new QTimer(this);
        this->d->cacheUpdateTimer->setSingleShot(true);
        connect(this->d->cacheUpdateTimer, &QTimer::timeout, this, &XenConnection::onCacheUpdateTimer);
    }

    if (!this->d->cacheUpdaterRunning)
        this->d->cacheUpdateTimer->start(50);
    else
        this->d->updatesWaiting = true;
}

void XenConnection::onEventPollerCachePopulated()
{
    if (!this->d->cacheIsPopulated)
    {
        this->d->cacheIsPopulated = true;
        emit this->CachePopulated();
    }
}

void XenConnection::HandleHeartbeatConnectionLost()
{
    if (this->d->connectTask && this->d->connectTask->Connected)
        this->handleConnectionLostNewFlow();
}

void XenConnection::onEventPollerConnectionLost()
{
    this->handleConnectionLostNewFlow();
}

void XenConnection::handleConnectionLostNewFlow(AsyncOperation* initiator)
{
    // Something late from the previous connection mustn't end a new attempt
    if (!this->d->connectTask || !this->d->connectTask->Connected)
        return;

    this->d->connectTask->Connected = false;
    qWarning() << "XenConnection: Lost connection to" << this->d->host;

    // C# HandleConnectionLost: cancel this connection's operations, unless something (a network
    // reconfiguration, a certificate change) said the drop was coming
    if (!this->d->expectDisruption)
        this->cancelOperations(initiator);

    QString poolName;
    bool haEnabled = false;
    QString coordinatorAddress;
    this->updatePoolMembersFromCache(&poolName, &haEnabled, &coordinatorAddress);

    const QString hostnameWithPort = QString("%1:%2").arg(this->d->host).arg(this->d->port);
    this->d->lastCoordinatorHostname = this->d->host;
    if (poolName.isEmpty())
        this->d->lastConnectionFullName = hostnameWithPort;
    else
        this->d->lastConnectionFullName = QString("'%1' (%2)").arg(poolName, hostnameWithPort);

    const QStringList members = this->GetPoolMembers();
    this->EndConnect(true, false);

    if (!members.isEmpty() && coordinatorAddress == members.first() && members.size() > 1)
        this->SetCurrentPoolMemberIndex(1);

    const bool searchCoordinator = (this->d->coordinatorMayChange || haEnabled) &&
                                   members.count() > 1;
    if (searchCoordinator)
    {
        this->d->findingNewCoordinator = true;
        this->d->findingNewCoordinatorStartedAt = QDateTime::currentDateTimeUtc();
        this->startReconnectCoordinatorTimer(kSearchNewCoordinatorTimeoutMs);
    } else
    {
        this->d->findingNewCoordinator = false;
        this->startReconnectSingleHostTimer();
    }

    emit this->ConnectionLost();
}

int XenConnection::reconnectHostTimeoutMs() const
{
    if (this->d->eventPollerThread && !this->d->eventPollerThread->isRunning())
        return kReconnectShortTimeoutMs;
    return kReconnectHostTimeoutMs;
}

void XenConnection::startReconnectSingleHostTimer()
{
    const int timeoutMs = this->reconnectHostTimeoutMs();
    if (!this->d->reconnectionTimer)
        this->d->reconnectionTimer = new QTimer(this);

    this->d->reconnectionTimer->setSingleShot(!this->d->expectDisruption);
    QObject::disconnect(this->d->reconnectionTimer, nullptr, nullptr, nullptr);
    connect(this->d->reconnectionTimer, &QTimer::timeout,
            this, &XenConnection::reconnectSingleHostTimer);

    const QString target = this->d->lastConnectionFullName.isEmpty()
        ? this->d->host
        : this->d->lastConnectionFullName;
    emit this->ConnectionMessageChanged(
        QString("Connection lost. Reconnecting to %1 in %2 seconds...")
            .arg(target)
            .arg(timeoutMs / 1000));

    this->d->reconnectionTimer->start(timeoutMs);
}

void XenConnection::startReconnectCoordinatorTimer(int timeoutMs)
{
    if (!this->d->reconnectionTimer)
        this->d->reconnectionTimer = new QTimer(this);

    this->d->reconnectionTimer->setSingleShot(true);
    QObject::disconnect(this->d->reconnectionTimer, nullptr, nullptr, nullptr);
    connect(this->d->reconnectionTimer, &QTimer::timeout,
            this, &XenConnection::reconnectCoordinatorTimer);

    const QString target = this->d->lastConnectionFullName.isEmpty()
        ? this->d->host
        : this->d->lastConnectionFullName;
    emit this->ConnectionMessageChanged(
        QString("Searching for pool coordinator for %1. Retrying in %2 seconds...")
            .arg(target)
            .arg(timeoutMs / 1000));

    this->d->reconnectionTimer->start(timeoutMs);
}

void XenConnection::reconnectSingleHostTimer()
{
    if (this->IsConnected())
    {
        this->d->reconnectionTimer->stop();
        return;
    }

    if (this->InProgress())
        return;

    if (!this->d->expectDisruption && this->d->reconnectionTimer)
        this->d->reconnectionTimer->stop();

    emit this->ConnectionReconnecting();
    this->BeginConnect(false, this->d->promptForNewPassword);
}

void XenConnection::reconnectCoordinatorTimer()
{
    if (this->IsConnected() || this->InProgress())
        return;

    const QString nextMember = this->GetNextPoolMember();
    if (!nextMember.isEmpty())
        this->SetHostname(nextMember);

    emit this->ConnectionMessageChanged(tr("Retrying pool member %1...").arg(this->d->host));
    this->reconnectCoordinator();
}

void XenConnection::reconnectCoordinator()
{
    qInfo() << "XenConnection: Looking for the coordinator of" << this->d->lastConnectionFullName << "on" << this->d->host;
    emit this->ConnectionReconnecting();
    this->BeginConnect(false, this->d->promptForNewPassword);
}

bool XenConnection::continueCoordinatorSearch(const QStringList& description)
{
    if (!this->d->findingNewCoordinator)
        return false;

    const QString code = description.value(0);
    if (code == Failure::RBAC_PERMISSION_DENIED)
        return false;

    const QString coordinator = description.value(1);
    if (code == Failure::HOST_IS_SLAVE && !coordinator.isEmpty())
    {
        const QString pool = this->d->lastCoordinatorHostname.isEmpty() ? this->d->host : this->d->lastCoordinatorHostname;
        this->SetHostname(coordinator);
        emit this->ConnectionMessageChanged(
            tr("Connection to %1: redirecting to the pool coordinator at %2").arg(pool, coordinator));
        this->reconnectCoordinator();
        return true;
    }

    if (!this->poolMemberRemaining())
    {
        // A member that answered is there, but no use. The others may still be starting.
        if (!code.isEmpty() && code != "TRANSPORT_ERROR") // ConnectionWorker's, for a login that got no answer
            return false;

        const QDateTime startedAt = this->d->findingNewCoordinatorStartedAt;
        const bool timeLeft = startedAt.isValid() &&
            startedAt.msecsTo(QDateTime::currentDateTimeUtc()) < kSearchNewCoordinatorStopAfterMs;
        if (this->d->expectDisruption || timeLeft)
        {
            this->ResetPoolMemberIndex();
        } else if (!this->d->lastCoordinatorHostname.isEmpty())
        {
            qWarning() << "XenConnection: No coordinator found for" << this->d->lastConnectionFullName << "- trying the old one a last time";
            this->d->findingNewCoordinator = false;
            this->SetHostname(this->d->lastCoordinatorHostname);
            this->reconnectCoordinator();
            return true;
        }
    }

    if (!this->poolMemberRemaining())
        return false;

    this->startReconnectCoordinatorTimer(kSearchNextSupporterTimeoutMs);
    return true;
}

void XenConnection::handleConnectFailure(const QSharedPointer<ConnectTask>& task, const QString& reason, const QStringList& description)
{
    // Ended, and perhaps replaced by a newer attempt, while this was on its way
    if (this->d->connectTask != task)
        return;

    // The thread has nothing left to do. BeginConnect doesn't start another one during this attempt.
    if (this->d->connectThread)
        this->d->connectThread->wait();

    if (task->Cancelled)
    {
        this->EndConnect();
        return;
    }

    if (task->Connected)
    {
        this->handleConnectionLostNewFlow();
        return;
    }

    // C# HandleConnectionResult: we never connected
    this->d->connectTask.reset();
    releasePool(this);
    if (task->Session)
    {
        // Lost during the first synchronization
        this->SetSession(nullptr);
        this->logoutSession(task->Session, false);
        task->Session = nullptr;
        if (this->d->cache)
            this->d->cache->Clear();
    }

    this->d->lastFailureDescription = description;
    qWarning() << "XenConnection: Failed to connect to" << this->d->host << ":" << reason;

    if (this->continueCoordinatorSearch(description))
        return;

    this->d->findingNewCoordinator = false;
    if (!this->d->preventResettingPasswordPrompt)
        this->d->promptForNewPassword = PasswordPrompt();

    // The handlers of the result may show a message and wait for the user
    QMetaObject::invokeMethod(this, &XenConnection::ConnectionStateChanged, Qt::QueuedConnection);
    emit this->ConnectionResult(false, reason);
}

bool XenConnection::poolMemberRemaining() const
{
    QMutexLocker locker(&this->d->poolMembersMutex);
    return this->d->poolMemberIndex < this->d->poolMembers.count();
}

void XenConnection::updatePoolMembersFromCache(QString* poolName,
                                               bool* haEnabled,
                                               QString* coordinatorAddress)
{
    if (poolName)
        poolName->clear();
    if (haEnabled)
        *haEnabled = false;
    if (coordinatorAddress)
        coordinatorAddress->clear();

    if (!this->d->cache)
        return;

    QVariantMap poolData;
    const QList<QVariantMap> pools = this->d->cache->GetAllData("pool");
    if (!pools.isEmpty())
        poolData = pools.first();

    const QString resolvedPoolName = poolData.value("name_label").toString();
    if (poolName)
        *poolName = resolvedPoolName.isEmpty() ? poolData.value("name").toString() : resolvedPoolName;

    if (haEnabled)
        *haEnabled = poolData.value("ha_enabled", false).toBool();

    QVariant masterVar = poolData.value("master");
    QString masterRef;
    if (masterVar.type() == QVariant::List)
    {
        const QVariantList masterList = masterVar.toList();
        if (!masterList.isEmpty())
            masterRef = masterList.first().toString();
    } else
    {
        masterRef = masterVar.toString();
    }

    QString resolvedCoordinator;
    if (!masterRef.isEmpty())
    {
        const QVariantMap hostData = this->d->cache->ResolveObjectData(XenObjectType::Host, masterRef);
        resolvedCoordinator = hostData.value("address").toString();
    }

    if (coordinatorAddress)
        *coordinatorAddress = resolvedCoordinator;

    QStringList members;
    const QList<QVariantMap> hosts = this->d->cache->GetAllData("host");
    for (const QVariantMap& hostData : hosts)
    {
        const QString address = hostData.value("address").toString();
        if (!address.isEmpty())
            members.append(address);
    }

    if (!members.isEmpty() && !resolvedCoordinator.isEmpty())
    {
        members.removeAll(resolvedCoordinator);
        members.prepend(resolvedCoordinator);
    }

    if (!members.isEmpty())
        this->SetPoolMembers(members);
}

bool XenConnection::claimPool(const QSharedPointer<ConnectTask>& task, const QVariantList& events, QString* reason)
{
    ClaimedPool pool;
    QString coordinatorRef;
    QHash<QString, QVariantMap> hosts;
    for (const QVariant& eventVar : events)
    {
        const QVariantMap event = eventVar.toMap();
        const XenObjectType type = XenObject::TypeFromString(valueForKeys(event, {"class_", "class"}));
        const QString ref = valueForKeys(event, {"opaqueRef", "ref"});
        const QVariantMap record = event.value("snapshot").toMap();
        if (type == XenObjectType::Host)
        {
            hosts.insert(ref, record);
        } else if (type == XenObjectType::Pool)
        {
            pool.Ref = ref;
            pool.Name = record.value("name_label").toString();
            coordinatorRef = record.value("master").toString();
        }
    }
    pool.CoordinatorAddress = hosts.value(coordinatorRef).value("address").toString();
    if (pool.Name.isEmpty())
        pool.Name = hosts.value(coordinatorRef).value("name_label").toString();

    const QList<XenConnection*> connections = Xen::ConnectionsManager::instance()->GetAllConnections();
    QMutexLocker locker(&claimedPoolsMutex);
    if (task->Cancelled || pool.Ref.isEmpty())
        return true;
    for (auto it = claimedPools.constBegin(); it != claimedPools.constEnd(); ++it)
    {
        if (it.key() == this || it->Ref != pool.Ref || !connections.contains(it.key()))
            continue;

        // CA-15633: a backup of a server has the same references
        *reason = it->CoordinatorAddress == pool.CoordinatorAddress
            ? tr("You are already connected to '%1'.").arg(it->Name)
            : tr("The server you are connecting to has been restored from a backup of '%1', a server you are already connected to.\n\n"
                 "This is a potentially dangerous operation and is not allowed.").arg(it->Name);
        this->d->lastFailureDescription = QStringList{CONNECTION_EXISTS};
        this->d->findingNewCoordinator = false;
        return false;
    }
    claimedPools.insert(this, pool);
    return true;
}

bool XenConnection::connectWorkerThread(const QSharedPointer<ConnectTask>& task, QString* reason)
{
    if (task->Cancelled)
        return false;

    bool userCancelled = false;
    PasswordPrompt prompt;
    if (this->d->promptForNewPassword)
    {
        prompt = [ask = this->d->promptForNewPassword, task](QString* username, QString* password) {
            // C# PromptLock: after Connect All, ask for one server at a time
            static QMutex promptMutex;
            QMutexLocker locker(&promptMutex);
            return !task->Cancelled && ask(username, password);
        };
    }

    QString error;
    QString redirectHost;
    Session* session = this->GetNewSession(this->d->host,
                                           this->d->port,
                                           this->d->username,
                                           this->d->password,
                                           false,
                                           prompt,
                                           &error,
                                           &redirectHost,
                                           [task]() { return task->Cancelled.load(); },
                                           &userCancelled);

    if (task->Cancelled)
    {
        // Ended while we were logging in, so nobody else knows about this session
        if (session)
        {
            XenConnection* transport = session->GetConnection();
            session->LogoutWithoutDisconnect();
            delete transport;
        }
        return false;
    }

    if (!session)
    {
        *reason = !error.isEmpty() ? error : QString("Connection failed");
        if (userCancelled)
        {
            // C# CancelledException: the user knows, there is nothing to report
            QMetaObject::invokeMethod(this, [this, task]() {
                if (this->d->connectTask == task)
                    this->EndConnect();
            }, Qt::QueuedConnection);
            return true;
        }
        return false;
    }

    // Nothing in the synchronization takes long, unless the server is gone
    session->SetRequestTimeout(Session::SHORT_TIMEOUT_MS);
    task->Session = session;
    this->SetSession(session);
    this->d->expectPasswordIsCorrect = true;
    emit this->ConnectionMessageChanged(QString("Synchronizing with %1...").arg(this->d->host));

    XenRpcAPI api(session);
    QString token;

    // Populate cache using event.from
    if (this->d->cache)
        this->d->cache->Clear();

    // Preload roles (not delivered by event.from)
    try
    {
        qDebug() << "XenConnection: Preloading roles via role.get_all_records";
        QVariantList roleParams;
        roleParams.append(session->GetSessionID());
        QByteArray roleRequest = api.BuildJsonRpcCall("role.get_all_records", roleParams);
        QByteArray roleResponse = session->SendApiRequest(QString::fromUtf8(roleRequest));
        if (!roleResponse.isEmpty())
        {
            QVariant parsed = api.ParseJsonRpcResponse(roleResponse);
            QVariant roleData = parsed;
            if (Misc::QVariantIsMap(parsed))
            {
                QVariantMap map = parsed.toMap();
                if (map.contains("Value"))
                    roleData = map.value("Value");
            }

            if (Misc::QVariantIsMap(roleData))
            {
                QVariantMap roles = roleData.toMap();
                qDebug() << "XenConnection: Role records fetched:" << roles.size();
                for (auto it = roles.constBegin(); it != roles.constEnd(); ++it)
                {
                    QString roleRef = it.key();
                    QVariantMap roleRecord = it.value().toMap();
                    roleRecord["ref"] = roleRef;
                    roleRecord["opaqueRef"] = roleRef;
                    if (this->d->cache)
                        this->d->cache->Update(XenObjectType::Role, roleRef, roleRecord);
                }
            }
        }
    } catch (const std::exception& exn)
    {
        qWarning() << "XenLib::populateCache - Failed to fetch role records:" << exn.what();
    }

    qDebug() << "XenConnection: Calling event.from for initial cache population";
    QVariantMap eventBatch = api.EventFrom(QStringList() << "*", "", 30.0);
    if (eventBatch.contains("token"))
        token = eventBatch.value("token").toString();
    else
        throw std::runtime_error("The server sent no data");

    QVariantList events = eventBatch.value("events").toList();
    qDebug() << "XenConnection: event.from returned events:" << events.size();
    if (!this->claimPool(task, events, reason))
        return false;
    for (const QVariant& eventVar : events)
    {
        QVariantMap event = eventVar.toMap();
        const QString objectClass = valueForKeys(event, {"class_", "class"});
        const QString operation = event.value("operation").toString();
        const QString objectRef = valueForKeys(event, {"opaqueRef", "ref"});
        const QVariant snapshot = event.value("snapshot");

        if (objectClass.isEmpty() || objectRef.isEmpty())
            continue;

        if (objectClass == "session" || objectClass == "event" || objectClass == "user" || objectClass == "secret")
        {
            continue;
        }

        if ((operation == "add" || operation == "mod") &&
            snapshot.isValid() && Misc::QVariantIsMap(snapshot))
        {
            QVariantMap objectData = snapshot.toMap();
            objectData["ref"] = objectRef;
            objectData["opaqueRef"] = objectRef;
            XenObjectType objectType = XenObject::TypeFromString(objectClass);
            if (this->d->cache && objectType != XenObjectType::Null)
                this->d->cache->Update(objectType, objectRef, objectData);
        }
    }

    // Cache explicit console records
    try
    {
        qDebug() << "XenConnection: Preloading console.get_all_records";
        QVariantList consoleParams;
        consoleParams.append(session->GetSessionID());
        QByteArray consoleRequest = api.BuildJsonRpcCall("console.get_all_records", consoleParams);
        QByteArray consoleResponse = session->SendApiRequest(QString::fromUtf8(consoleRequest));
        if (!consoleResponse.isEmpty())
        {
            QVariant parsed = api.ParseJsonRpcResponse(consoleResponse);
            QVariant responseData = parsed;
            if (Misc::QVariantIsMap(parsed))
            {
                QVariantMap map = parsed.toMap();
                if (map.contains("Value"))
                    responseData = map.value("Value");
            }

            if (Misc::QVariantIsMap(responseData))
            {
                QVariantMap consolesMap = responseData.toMap();
                qDebug() << "XenConnection: Console records fetched:" << consolesMap.size();
                for (auto it = consolesMap.constBegin(); it != consolesMap.constEnd(); ++it)
                {
                    QString consoleRef = it.key();
                    QVariantMap consoleData = it.value().toMap();
                    consoleData["ref"] = consoleRef;
                    consoleData["opaqueRef"] = consoleRef;
                    if (this->d->cache)
                        this->d->cache->Update(XenObjectType::Console, consoleRef, consoleData);
                }
            }
        }
    } catch (const std::exception& exn)
    {
        qWarning() << "XenLib::populateCache - Failed to fetch console records:" << exn.what();
    }

    if (task->Cancelled)
        return false;

    // Match the C# connection flow: the connection is not considered connected
    // until the initial cache contains the pool and coordinator objects.
    session->SetRequestTimeout(Session::STANDARD_TIMEOUT_MS);
    task->Connected = true;
    this->d->cacheIsPopulated = true;
    qDebug() << "XenConnection: Cache populated, emitting cachePopulated";
    emit this->CachePopulated();

    if (!this->d->eventPollerThread)
    {
        // It belongs to the thread of this object, because the current one is about to end
        QThread* thread = new QThread();
        thread->moveToThread(this->thread());
        connect(thread, &QThread::finished, thread, &QObject::deleteLater);
        waitForAtExit(thread);
        this->d->eventPollerThread = thread;
        this->d->eventPollerThread->start();
    }

    if (!this->d->eventPoller)
    {
        this->d->eventPoller = new EventPoller();
        this->d->eventPoller->moveToThread(this->d->eventPollerThread);
        connect(this->d->eventPoller, &EventPoller::eventReceived, this, &XenConnection::onEventPollerEventReceived);
        connect(this->d->eventPoller, &EventPoller::cachePopulated, this, &XenConnection::onEventPollerCachePopulated);
        connect(this->d->eventPoller, &EventPoller::connectionLost, this, &XenConnection::onEventPollerConnectionLost);
        connect(this->d->eventPoller, &EventPoller::taskAdded, this, &XenConnection::TaskAdded);
        connect(this->d->eventPoller, &EventPoller::taskModified, this, &XenConnection::TaskModified);
        connect(this->d->eventPoller, &EventPoller::taskDeleted, this, &XenConnection::TaskDeleted);
    }

    const QStringList classes = { "*" };

    // Runs on the poller's thread, where EndConnect also queues its Stop and the deletion. By then
    // this->d->eventPoller may be null and the session gone.
    EventPoller* poller = this->d->eventPoller;
    const QPointer<Session> pollerSession(session);
    QMetaObject::invokeMethod(poller, [poller, pollerSession, classes, token]()
    {
        poller->Reset();
        if (!pollerSession)
            return;
        poller->Initialize(pollerSession);
        poller->Start(classes, token);
    }, Qt::QueuedConnection);

    emit this->ConnectionResult(true, QString());
    emit this->ConnectionStateChanged();
    return true;
}

ConnectTask* XenConnection::GetConnectTask() const
{
    return this->d->connectTask.data();
}

bool XenConnection::InProgress() const
{
    return !this->d->connectTask.isNull();
}

bool XenConnection::IsReconnectPending() const
{
    return this->d->reconnectionTimer && this->d->reconnectionTimer->isActive();
}

bool XenConnection::IsConnected() const
{
    return this->d->connected || (this->d->connectTask && this->d->connectTask->Connected);
}

void XenConnection::InterruptTransport()
{
    if (this->d->worker)
        this->d->worker->RequestStop();
}

bool XenConnection::IsTransportConnected() const
{
    return this->d->worker && this->d->worker->IsTransportConnected();
}

bool XenConnection::IsCertificateRejected() const
{
    return this->d->worker && this->d->worker->IsCertificateRejected();
}

Session* XenConnection::GetConnectSession() const
{
    return this->d->connectTask ? this->d->connectTask->Session : nullptr;
}

QStringList XenConnection::GetLastFailureDescription() const
{
    return this->d->lastFailureDescription;
}

bool XenConnection::GetSaveDisconnected() const
{
    return this->d->saveDisconnected;
}

void XenConnection::SetSaveDisconnected(bool save)
{
    this->d->saveDisconnected = save;
}

bool XenConnection::GetExpectPasswordIsCorrect() const
{
    return this->d->expectPasswordIsCorrect;
}

void XenConnection::SetExpectPasswordIsCorrect(bool expect)
{
    this->d->expectPasswordIsCorrect = expect;
}

bool XenConnection::GetSuppressErrors() const
{
    return this->d->suppressErrors;
}

void XenConnection::SetSuppressErrors(bool suppress)
{
    this->d->suppressErrors = suppress;
}

bool XenConnection::GetPreventResettingPasswordPrompt() const
{
    return this->d->preventResettingPasswordPrompt;
}

void XenConnection::SetPreventResettingPasswordPrompt(bool prevent)
{
    this->d->preventResettingPasswordPrompt = prevent;
}

bool XenConnection::GetFromDialog() const
{
    return this->d->fromDialog;
}

void XenConnection::SetFromDialog(bool fromDialog)
{
    this->d->fromDialog = fromDialog;
}

QByteArray XenConnection::SendRequest(const QByteArray& data, int timeoutMs)
{
    if (!this->d->worker || !this->d->worker->isRunning())
    {
        qWarning() << "XenConnection::sendRequest: Not connected or no worker";
        return QByteArray();
    }

    // Queue request to worker thread (emitSignal=false for blocking calls)
    // This prevents spurious "Unknown request ID" warnings for sync calls like EventPoller
    int requestId = this->d->worker->QueueRequest(data, false, timeoutMs);

    //qDebug() << "Created sync request with ID: " << requestId;

    // Wait for response (blocking)
    QByteArray response = this->d->worker->WaitForResponse(requestId, timeoutMs);

    return response;
}

int XenConnection::SendRequestAsync(const QByteArray& data)
{
    if (!this->d->worker || !this->d->worker->isRunning())
    {
        qWarning() << "XenConnection::sendRequestAsync: Not connected or no worker";
        return -1;
    }

    // Queue request to worker thread and return immediately (non-blocking)
    int requestId = this->d->worker->QueueRequest(data);

    // Response will be delivered via apiResponse signal
    return requestId;
}

// Worker signal handlers
void XenConnection::onWorkerEstablished()
{
    qDebug() << "XenConnection: Worker established TCP/SSL connection";
    this->d->connected = true;
    // Note: sessionId will be set after XenSession::login() succeeds
    emit this->Connected();
}

void XenConnection::onWorkerFailed(const QString& error)
{
    qWarning() << "XenConnection: Worker failed:" << error;
    this->d->connected = false;
    this->d->sessionId.clear();
    emit this->Error(error);
}

void XenConnection::onWorkerFinished()
{
    // qDebug() << "XenConnection: Worker finished";
    if (this->d->connected)
    {
        this->d->connected = false;
        this->d->sessionId.clear();
        emit this->Disconnected();
    }
}

void XenConnection::onWorkerProgress(const QString& message)
{
    emit this->ProgressUpdate(message);
}

void XenConnection::onWorkerCacheData(const QByteArray& data)
{
    emit this->CacheDataReceived(data);
}

void XenConnection::onWorkerApiResponse(int requestId, const QByteArray& response)
{
    // Forward the worker's apiResponse signal to our own apiResponse signal
    emit this->ApiResponse(requestId, response);
}

// Session association methods
void XenConnection::SetSession(Session* session)
{
    this->d->session = session;
}

Session* XenConnection::GetSession() const
{
    return this->d->session;
}

// Pool member tracking methods
void XenConnection::SetPoolMembers(const QStringList& members)
{
    QMutexLocker locker(&this->d->poolMembersMutex);
    this->d->poolMembers = members;
    this->d->poolMemberIndex = 0;
}

QStringList XenConnection::GetPoolMembers() const
{
    QMutexLocker locker(&this->d->poolMembersMutex);
    return this->d->poolMembers;
}

int XenConnection::GetCurrentPoolMemberIndex() const
{
    QMutexLocker locker(&this->d->poolMembersMutex);
    return this->d->poolMemberIndex;
}

void XenConnection::SetCurrentPoolMemberIndex(int index)
{
    QMutexLocker locker(&this->d->poolMembersMutex);
    this->d->poolMemberIndex = index;
}

bool XenConnection::HasMorePoolMembers() const
{
    QMutexLocker locker(&this->d->poolMembersMutex);
    return this->d->poolMemberIndex < this->d->poolMembers.count();
}

QString XenConnection::GetNextPoolMember()
{
    QMutexLocker locker(&this->d->poolMembersMutex);
    if (this->d->poolMemberIndex < this->d->poolMembers.count())
    {
        QString member = this->d->poolMembers[this->d->poolMemberIndex];
        this->d->poolMemberIndex++;
        return member;
    }
    return QString();
}

void XenConnection::ResetPoolMemberIndex()
{
    QMutexLocker locker(&this->d->poolMembersMutex);
    this->d->poolMemberIndex = 0;
}

// Coordinator tracking methods
QString XenConnection::GetLastCoordinatorHostname() const
{
    return this->d->lastCoordinatorHostname;
}

void XenConnection::SetLastCoordinatorHostname(const QString& hostname)
{
    this->d->lastCoordinatorHostname = hostname;
}

bool XenConnection::IsFindingNewCoordinator() const
{
    return this->d->findingNewCoordinator;
}

void XenConnection::SetFindingNewCoordinator(bool finding)
{
    this->d->findingNewCoordinator = finding;
}

QDateTime XenConnection::GetFindingNewCoordinatorStartedAt() const
{
    return this->d->findingNewCoordinatorStartedAt;
}

void XenConnection::SetFindingNewCoordinatorStartedAt(const QDateTime& time)
{
    this->d->findingNewCoordinatorStartedAt = time;
}

// Failover state methods
bool XenConnection::GetExpectDisruption() const
{
    return this->d->expectDisruption;
}

void XenConnection::SetExpectDisruption(bool expect)
{
    this->d->expectDisruption = expect;
}

bool XenConnection::GetCoordinatorMayChange() const
{
    return this->d->coordinatorMayChange;
}

void XenConnection::SetCoordinatorMayChange(bool mayChange)
{
    this->d->coordinatorMayChange = mayChange;
}

qint64 XenConnection::GetServerTimeOffsetSeconds() const
{
    return this->d->serverTimeOffsetSeconds;
}

void XenConnection::SetServerTimeOffsetSeconds(qint64 offsetSeconds)
{
    this->d->serverTimeOffsetSeconds = offsetSeconds;
}

// Cache access (each connection has its own cache)
// TODO this functions is called all over the place and we verify if it didn't return NULL, this can never return NULL so we need to cleanup that code and remove all those redundant checks
XenCache* XenConnection::GetCache() const
{
    return this->d->cache;
}

MetricUpdater* XenConnection::GetMetricUpdater() const
{
    return this->d->metricUpdater;
}

void XenConnection::SetMetricUpdater(MetricUpdater* metricUpdater)
{
    this->d->metricUpdater = metricUpdater;
}

QVariantMap XenConnection::WaitForCacheData(const QString& type,
                                            const QString& ref,
                                            int timeoutMs,
                                            const std::function<bool()>& cancelling) const
{
    if (!this->d->cache || ref.isEmpty())
        return QVariantMap();

    QElapsedTimer timer;
    timer.start();

    QMutexLocker locker(&this->d->waitForCacheMutex);

    while (timer.elapsed() < timeoutMs)
    {
        if (cancelling && cancelling())
            return QVariantMap();

        QVariantMap data = this->d->cache->ResolveObjectData(type, ref);
        if (!data.isEmpty())
            return data;

        int remaining = timeoutMs - static_cast<int>(timer.elapsed());
        int waitMs = qMin(500, remaining);
        if (waitMs <= 0)
            break;

        this->d->waitForCacheCondition.wait(&this->d->waitForCacheMutex, waitMs);
    }

    return QVariantMap();
}

QSharedPointer<XenObject> XenConnection::WaitForCacheObject(const QString& type, const QString& ref, int timeoutMs, const std::function<bool()>& cancelling) const
{
    if (!this->d->cache || ref.isEmpty())
        return QSharedPointer<XenObject>();

    QElapsedTimer timer;
    timer.start();

    QMutexLocker locker(&this->d->waitForCacheMutex);

    while (timer.elapsed() < timeoutMs)
    {
        if (cancelling && cancelling())
            return QSharedPointer<XenObject>();

        QSharedPointer<XenObject> obj = this->d->cache->ResolveObject(type, ref);
        if (obj)
            return obj;

        int remaining = timeoutMs - static_cast<int>(timer.elapsed());
        int waitMs = qMin(500, remaining);
        if (waitMs <= 0)
            break;

        this->d->waitForCacheCondition.wait(&this->d->waitForCacheMutex, waitMs);
    }

    return QSharedPointer<XenObject>();
}
