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

#include "asyncoperation.h"
#include "session.h"
#include "network/connection.h"
#include "api.h"
#include "pool.h"
#include "role.h"
#include "host.h"
#include "vm.h"
#include "sr.h"
#include "failure.h"
#include "../xencache.h"
#include "xenlib/operations/operationmanager.h"
#include <QtCore/QDebug>
#include <QtCore/QEvent>
#include <QtCore/QMutexLocker>
#include <QtCore/QTimer>
#include <QtCore/QThread>
#include <QtCore/QThreadPool>
#include <QtCore/QRunnable>
#include <QtCore/QScopeGuard>
#include <QtCore/QCoreApplication>
#include <QtCore/QMetaObject>
#include <QtCore/QXmlStreamReader>

// Define static const members
const int AsyncOperation::TASK_POLL_INTERVAL_MS;
const int AsyncOperation::DEFAULT_TIMEOUT_MS;

int AsyncOperation::totalActions = 0;

namespace
{
    // A session and its connection live on the thread that created them
    void deleteSession(XenAPI::Session* session)
    {
        if (!session)
            return;

        if (session->thread() == QThread::currentThread())
            delete session;
        else
            session->deleteLater();
    }

    //! Sent by the running thread when it is done with an operation that has to be deleted.
    //! Not another deleteLater(), because Qt 6 ignores all but the first one.
    const QEvent::Type DeleteOperationEvent = static_cast<QEvent::Type>(QEvent::registerEventType());

    QMutex elevatedLoginHandlerMutex;
    AsyncOperation::ElevatedLoginHandler elevatedLoginHandler;
}

// AsyncOperation Implementation

AsyncOperation::AsyncOperation(XenConnection* connection, const QString& title, const QString& description, QObject* parent)
    : AsyncOperation(connection, title, description, false, parent)
{
}

AsyncOperation::AsyncOperation(XenConnection* connection, const QString& title, const QString& description, bool suppressHistory, QObject* parent)
    : QObject(parent), m_connection(connection), m_title(title), m_description(description), m_session(nullptr), m_state(NotStarted), m_suppressHistory(suppressHistory), m_safeToExit(true)
{
    AsyncOperation::totalActions++;
    OperationManager::instance()->RegisterOperation(this);
}

AsyncOperation::AsyncOperation(const QString& title, const QString& description, QObject* parent)
    : AsyncOperation(nullptr, title, description, false, parent)
{
}

AsyncOperation::AsyncOperation(const QString& title, const QString& description, bool suppressHistory, QObject* parent)
    : AsyncOperation(nullptr, title, description, suppressHistory, parent)
{
}

AsyncOperation::~AsyncOperation()
{
    // Clean up session if we own it
    this->destroySession();
    AsyncOperation::totalActions--;
}

// Property getters
QString AsyncOperation::GetTitle() const
{
    QMutexLocker locker(&this->m_mutex);
    return this->m_title;
}

void AsyncOperation::SetTitle(const QString& title)
{
    QMutexLocker locker(&this->m_mutex);
    if (this->m_title != title)
    {
        this->m_title = title;
        locker.unlock();
        emit this->titleChanged(title);
    }
}

QString AsyncOperation::GetDescription() const
{
    QMutexLocker locker(&this->m_mutex);
    return this->m_description;
}

void AsyncOperation::SetDescription(const QString& description)
{
    QMutexLocker locker(&this->m_mutex);
    if (this->m_description != description)
    {
        this->m_description = description;
        locker.unlock();
        emit this->descriptionChanged(description);
    }
}

XenConnection* AsyncOperation::GetConnection() const
{
    return this->m_connection;
}

void AsyncOperation::SetConnection(XenConnection* connection)
{
    this->m_connection = connection;
}

XenAPI::Session *AsyncOperation::GetSession() const
{
    return this->m_session;
}

int AsyncOperation::GetPercentComplete() const
{
    QMutexLocker locker(&this->m_mutex);
    return this->m_percentComplete;
}

void AsyncOperation::SetPercentComplete(int percent)
{
    QMutexLocker locker(&this->m_mutex);
    percent = qBound(0, percent, 100);
    if (this->m_percentComplete != percent)
    {
        this->m_percentComplete = percent;
        locker.unlock();
        emit this->progressChanged(percent);
    }
}

// State management
AsyncOperation::OperationState AsyncOperation::GetState() const
{
    QMutexLocker locker(&this->m_mutex);
    return this->m_state;
}

bool AsyncOperation::IsRunning() const
{
    return this->GetState() == Running;
}

bool AsyncOperation::IsCompleted() const
{
    return this->GetState() == Completed;
}

bool AsyncOperation::IsCancelled() const
{
    return this->GetState() == Cancelled;
}

bool AsyncOperation::IsFailed() const
{
    return this->GetState() == Failed;
}

// Error handling
QString AsyncOperation::GetErrorMessage() const
{
    QMutexLocker locker(&this->m_mutex);
    return this->m_errorMessage;
}

QString AsyncOperation::GetShortErrorMessage() const
{
    QMutexLocker locker(&this->m_mutex);
    return this->m_shortErrorMessage;
}

QStringList AsyncOperation::GetErrorDetails() const
{
    QMutexLocker locker(&this->m_mutex);
    return this->m_errorDetails;
}

bool AsyncOperation::HasError() const
{
    QMutexLocker locker(&this->m_mutex);
    return !this->m_errorMessage.isEmpty();
}

// Cancellation
bool AsyncOperation::CanCancel() const
{
    QMutexLocker locker(&this->m_mutex);
    return this->m_canCancel && !this->m_cancelRequested && this->IsRunning();
}

bool AsyncOperation::IsCancelRequested() const
{
    QMutexLocker locker(&this->m_mutex);
    return this->m_cancelRequested || this->m_state == Cancelled;
}

void AsyncOperation::SetCanCancel(bool canCancel)
{
    QMutexLocker locker(&this->m_mutex);
    this->m_canCancel = canCancel;
}

// Result
QString AsyncOperation::GetResult() const
{
    QMutexLocker locker(&this->m_mutex);
    if (this->HasError())
    {
        return QString();
    }
    return this->m_result;
}

void AsyncOperation::SetResult(const QString& result)
{
    QMutexLocker locker(&this->m_mutex);
    this->m_result = result;
}

// Timing
QDateTime AsyncOperation::GetStartTime() const
{
    QMutexLocker locker(&this->m_mutex);
    return this->m_startTime;
}

QDateTime AsyncOperation::GetEndTime() const
{
    QMutexLocker locker(&this->m_mutex);
    return this->m_endTime;
}

qint64 AsyncOperation::GetElapsedTime() const
{
    QMutexLocker locker(&this->m_mutex);
    if (!this->m_startTime.isValid())
    {
        return 0;
    }

    QDateTime end = this->m_endTime.isValid() ? this->m_endTime : QDateTime::currentDateTime();
    return this->m_startTime.msecsTo(end);
}

// RBAC support
QStringList AsyncOperation::GetApiMethodsToRoleCheck() const
{
    QMutexLocker locker(&this->m_mutex);
    return this->m_apiMethodsToRoleCheck;
}

void AsyncOperation::AddApiMethodToRoleCheck(const QString& method, const QString& key)
{
    this->AddApiMethodToRoleCheck(Role::MethodWithKey(method, key));
}

void AsyncOperation::SetElevatedLogin(const ElevatedLogin& login)
{
    this->m_presetLogin = login;
}

bool AsyncOperation::IsElevated() const
{
    QMutexLocker locker(&this->m_mutex);
    return this->m_elevated;
}

void AsyncOperation::SetElevatedLoginHandler(const ElevatedLoginHandler& handler)
{
    QMutexLocker locker(&elevatedLoginHandlerMutex);
    elevatedLoginHandler = handler;
}

void AsyncOperation::AddApiMethodToRoleCheck(const QString& method)
{
    QMutexLocker locker(&this->m_mutex);
    if (!this->m_apiMethodsToRoleCheck.contains(method))
    {
        this->m_apiMethodsToRoleCheck.append(method);
    }
}

// Task management
QString AsyncOperation::GetRelatedTaskRef() const
{
    QMutexLocker locker(&this->m_mutex);
    return this->m_relatedTaskRef;
}

void AsyncOperation::SetRelatedTaskRef(const QString& taskRef)
{
    QMutexLocker locker(&this->m_mutex);
    this->m_relatedTaskRef = taskRef;
}

QString AsyncOperation::GetOperationUUID() const
{
    QMutexLocker locker(&this->m_mutex);
    return this->m_operationUuid;
}

void AsyncOperation::SetOperationUUID(const QString& uuid)
{
    QMutexLocker locker(&this->m_mutex);
    this->m_operationUuid = uuid;
}

QSharedPointer<Pool> AsyncOperation::GetPool() const
{
    QMutexLocker locker(&this->m_mutex);
    return this->m_pool;
}

void AsyncOperation::SetPool(QSharedPointer<Pool> pool)
{
    QMutexLocker locker(&this->m_mutex);
    this->m_pool = pool;
    if (pool)
    {
        // Inline add to m_appliesTo - already have mutex lock
        QString ref = pool->OpaqueRef();
        if (!ref.isEmpty() && !this->m_appliesTo.contains(ref))
        {
            this->m_appliesTo.append(ref);
        }
    }
}

QSharedPointer<Host> AsyncOperation::GetHost() const
{
    QMutexLocker locker(&this->m_mutex);
    return this->m_host;
}

void AsyncOperation::SetHost(QSharedPointer<Host> host)
{
    QMutexLocker locker(&this->m_mutex);
    this->m_host = host;
    if (host)
    {
        // Inline add to m_appliesTo - already have mutex lock
        QString ref = host->OpaqueRef();
        if (!ref.isEmpty() && !this->m_appliesTo.contains(ref))
        {
            this->m_appliesTo.append(ref);
        }

        // C# SetAppliesTo(host) also covers the server's pool (Helpers.GetPoolOfOne), so the
        // task shows up when filtering events by the pool
        this->appendPoolOfOne(host->GetConnection());
    }
}

void AsyncOperation::appendPoolOfOne(XenConnection* connection)
{
    // Caller holds m_mutex
    XenCache* cache = connection ? connection->GetCache() : nullptr;
    QSharedPointer<Pool> pool = cache ? cache->GetPoolOfOne() : QSharedPointer<Pool>();
    const QString ref = pool ? pool->OpaqueRef() : QString();
    if (!ref.isEmpty() && !this->m_appliesTo.contains(ref))
        this->m_appliesTo.append(ref);
}

QSharedPointer<VM> AsyncOperation::GetVM() const
{
    QMutexLocker locker(&this->m_mutex);
    return this->m_vm;
}

void AsyncOperation::SetVM(QSharedPointer<VM> vm)
{
    QMutexLocker locker(&this->m_mutex);
    this->m_vm = vm;
    if (vm)
    {
        QString ref;
        // If this is a snapshot, add the parent VM instead (matches C# ActionBase.VM setter)
        if (vm->IsSnapshot())
        {
            QString parentRef = vm->GetSnapshotOfRef();
            if (!parentRef.isEmpty())
            {
                ref = parentRef;
            } else
            {
                ref = vm->OpaqueRef();
            }
        } else
        {
            ref = vm->OpaqueRef();
        }

        // Inline add to m_appliesTo - already have mutex lock
        if (!ref.isEmpty() && !this->m_appliesTo.contains(ref))
        {
            this->m_appliesTo.append(ref);
        }

        // Add home host if available, and its pool (C# SetAppliesTo(vm.Home()))
        QString homeRef = vm->GetHomeRef();
        if (!homeRef.isEmpty() && !this->m_appliesTo.contains(homeRef))
        {
            this->m_appliesTo.append(homeRef);
        }
        if (!homeRef.isEmpty())
            this->appendPoolOfOne(vm->GetConnection());
    }
}

QSharedPointer<SR> AsyncOperation::GetSR() const
{
    QMutexLocker locker(&this->m_mutex);
    return this->m_sr;
}

void AsyncOperation::SetSR(QSharedPointer<SR> sr)
{
    QMutexLocker locker(&this->m_mutex);
    this->m_sr = sr;
    if (sr)
    {
        // Inline add to m_appliesTo - already have mutex lock
        QString ref = sr->OpaqueRef();
        if (!ref.isEmpty() && !this->m_appliesTo.contains(ref))
        {
            this->m_appliesTo.append(ref);
        }

        // Add home host if available and host is null (matches C# ActionBase.SR setter)
        if (!this->m_host)
        {
            QString homeRef = sr->HomeRef();
            if (!homeRef.isEmpty() && !this->m_appliesTo.contains(homeRef))
            {
                this->m_appliesTo.append(homeRef);
            }
            if (!homeRef.isEmpty())
                this->appendPoolOfOne(sr->GetConnection());
        }
    }
}

QSharedPointer<VM> AsyncOperation::GetTemplate() const
{
    QMutexLocker locker(&this->m_mutex);
    return this->m_vmTemplate;
}

void AsyncOperation::SetTemplate(QSharedPointer<VM> vmTemplate)
{
    QMutexLocker locker(&this->m_mutex);
    this->m_vmTemplate = vmTemplate;
    if (vmTemplate)
    {
        // Inline add to m_appliesTo - already have mutex lock
        QString ref = vmTemplate->OpaqueRef();
        if (!ref.isEmpty() && !this->m_appliesTo.contains(ref))
        {
            this->m_appliesTo.append(ref);
        }
    }
}

// GetAppliesToList list management
QStringList AsyncOperation::GetAppliesToList() const
{
    QMutexLocker locker(&this->m_mutex);
    return this->m_appliesTo;
}

void AsyncOperation::AddAppliesTo(const QString& opaqueRef)
{
    QMutexLocker locker(&this->m_mutex);
    if (!opaqueRef.isEmpty() && !this->m_appliesTo.contains(opaqueRef))
    {
        this->m_appliesTo.append(opaqueRef);
    }
}

void AsyncOperation::ClearAppliesTo()
{
    QMutexLocker locker(&this->m_mutex);
    this->m_appliesTo.clear();
}

// History suppression
bool AsyncOperation::SuppressHistory() const
{
    QMutexLocker locker(&this->m_mutex);
    return this->m_suppressHistory;
}

// Safe exit flag
bool AsyncOperation::IsSafeToExit() const
{
    QMutexLocker locker(&this->m_mutex);
    return this->m_safeToExit;
}

void AsyncOperation::SetSafeToExit(bool safe)
{
    QMutexLocker locker(&this->m_mutex);
    this->m_safeToExit = safe;
}

// Execution control
void AsyncOperation::RunAsync()
{
    QMutexLocker locker(&this->m_mutex);

    if (this->m_state != NotStarted)
    {
        qWarning() << "AsyncOperation: Cannot start operation that is already running or completed";
        return;
    }

    this->m_syncExecution = false;
    this->beginRun();
    this->setState(Running);
    this->m_startTime = QDateTime::currentDateTime();
    locker.unlock();

    emit this->started();

    // Run on QThreadPool (like C# ThreadPool.QueueUserWorkItem)
    //
    // IMPORTANT: This ensures run() executes on a background thread, NOT the UI thread.
    // The action thread will block when calling XenAPI methods (via sendRequest()),
    // but this is EFFICIENT blocking using QWaitCondition - the thread sleeps (zero CPU)
    // while ConnectionWorker handles network I/O on a separate thread.
    //
    // See docs/ASYNCOPERATION_THREADING.md for full architecture explanation.
    QThreadPool::globalInstance()->start([this]() {
        this->runOnWorkerThread();
        this->endRun();
    });
}

void AsyncOperation::RunAsync(bool autoDelete)
{
    {
        QMutexLocker locker(&this->m_mutex);
        this->m_autoDelete = autoDelete;
    }

    this->RunAsync();
}

void AsyncOperation::runOnWorkerThread()
{
    qDebug() << "[AsyncOperation] Starting runOnWorkerThread for:" << m_title;

    try
    {
        if (!this->acquireSession())
        {
            QMutexLocker locker(&this->m_mutex);
            this->m_endTime = QDateTime::currentDateTime();
            return;
        }

        qDebug() << "[AsyncOperation] Calling run() for:" << this->m_title;
        this->run();
        qDebug() << "[AsyncOperation] run() completed for:" << this->m_title;

        QMutexLocker locker(&this->m_mutex);
        if (this->m_state == Running)
        {
            qDebug() << "[AsyncOperation] Setting state to Completed for:" << m_title;
            this->setState(Completed);
            this->auditLogSuccess();
        } else
        {
            qWarning() << "[AsyncOperation] State is not Running after run():" << m_state << "for:" << m_title;
        }
        this->m_endTime = QDateTime::currentDateTime();
    } catch (const CancelledException&)
    {
        this->markCancelled();
        QMutexLocker locker(&this->m_mutex);
        this->m_endTime = QDateTime::currentDateTime();
    } catch (const Failure& failure)
    {
        qWarning() << "[AsyncOperation] The server refused" << m_title << ":" << failure.errorDescription();
        this->setError(failure.message(), failure.errorDescription());
        this->setState(Failed);
        this->auditLogFailure(failure.message());
        QMutexLocker locker(&this->m_mutex);
        this->m_endTime = QDateTime::currentDateTime();
    } catch (const std::exception& e)
    {
        qCritical() << "[AsyncOperation] Exception caught in runOnWorkerThread for:" << m_title << ":" << e.what();
        this->setError(QString::fromLocal8Bit(e.what()));
        this->setState(Failed);
        this->auditLogFailure(QString::fromLocal8Bit(e.what()));
        QMutexLocker locker(&this->m_mutex);
        this->m_endTime = QDateTime::currentDateTime();
    }

    qDebug() << "[AsyncOperation] runOnWorkerThread completed for:" << m_title;

    // Clean up session if we created it
    this->destroySession();
}

void AsyncOperation::beginRun()
{
    // Closing a dialog or a page must not destroy an operation that is still running, so it is
    // no longer the owner's child. It is still deleted with the owner, just not before it is done.
    QObject* owner = this->parent();
    if (owner && !this->m_syncExecution && this->thread() == QThread::currentThread())
    {
        this->setParent(nullptr);
        connect(owner, &QObject::destroyed, this, [this]()
        {
            this->blockSignals(true);
            this->deleteLater();
        });
    }

    QMutexLocker locker(&this->m_runGuard->mutex);
    this->m_runGuard->running = true;
}

void AsyncOperation::endRun()
{
    // The operation may be deleted as soon as the mutex is released, so keep the guard alive
    const std::shared_ptr<RunGuard> guard = this->m_runGuard;
    QMutexLocker locker(&guard->mutex);
    guard->running = false;
    // Whoever called RunSync() still needs the operation, for its result
    if (guard->deleteWhenDone || (this->m_autoDelete && !this->m_syncExecution))
        QCoreApplication::postEvent(this, new QEvent(DeleteOperationEvent));
}

bool AsyncOperation::event(QEvent* event)
{
    const bool deleteNow = event->type() == DeleteOperationEvent;
    if (deleteNow || event->type() == QEvent::DeferredDelete)
    {
        QMutexLocker locker(&this->m_runGuard->mutex);
        if (this->m_runGuard->running)
        {
            // Whoever asked for this must not hear from the operation again
            this->blockSignals(true);
            this->m_runGuard->deleteWhenDone = true;
            return true;
        }
    }

    if (deleteNow)
    {
        delete this;
        return true;
    }

    return QObject::event(event);
}

void AsyncOperation::RunSync(XenAPI::Session* session)
{
    QMutexLocker locker(&this->m_mutex);

    if (this->m_state != NotStarted)
    {
        qWarning() << "AsyncOperation: Cannot start operation that is already running or completed";
        return;
    }

    if (session)
    {
        this->m_session = session;
        this->m_ownsSession = false;
    }

    this->m_syncExecution = true;
    this->beginRun();
    const auto endRunLater = qScopeGuard([this]() { this->endRun(); });
    this->setState(Running);
    this->m_startTime = QDateTime::currentDateTime();
    locker.unlock();
    bool lockerIsLocked = false;  // Track lock state manually for Qt5 compatibility

    emit this->started();

    try
    {
        if (!this->acquireSession())
        {
            locker.relock();
            this->m_endTime = QDateTime::currentDateTime();
            return;
        }

        this->run();

        locker.relock();
        lockerIsLocked = true;
        if (this->m_state == Running)
        {
            this->setState(Completed);
            this->auditLogSuccess();
        }
    } catch (const CancelledException&)
    {
        this->markCancelled();
    } catch (const Failure& failure)
    {
        this->setError(failure.message(), failure.errorDescription());
        this->setState(Failed);
        this->auditLogFailure(failure.message());
    } catch (const std::exception& e)
    {
        this->setError(QString::fromLocal8Bit(e.what()));
        this->setState(Failed);
        this->auditLogFailure(QString::fromLocal8Bit(e.what()));
        if (!lockerIsLocked)
        {
            locker.relock();
            lockerIsLocked = true;
        }
    }

    if (!lockerIsLocked)
    {
        locker.relock();
        lockerIsLocked = true;
    }
    this->m_endTime = QDateTime::currentDateTime();
    locker.unlock();

    // Clean up session if we created it
    this->destroySession();
}

void AsyncOperation::Cancel()
{
    QMutexLocker locker(&this->m_mutex);

    if (!this->CanCancel())
        return;

    // The state changes when run() ends (C# CancellingAction). It may be too late, or the server may refuse.
    this->m_cancelRequested = true;
    locker.unlock();

    // Cancel related XenAPI task first (matches C# CancellingAction.Cancel)
    cancelRelatedTask();

    // Call subclass-specific cancellation logic
    this->onCancel();
}

void AsyncOperation::Skip()
{
    if (this->GetState() == NotStarted)
        this->setState(Cancelled);
}

// Protected helper methods
void AsyncOperation::setState(OperationState newState)
{
    QMutexLocker locker(&this->m_mutex);
    // What happens after an operation was cancelled doesn't change that it was cancelled
    if (this->m_state == Cancelled && (newState == Failed || newState == Completed))
        return;
    if (this->m_state != newState)
    {
        this->m_state = newState;
        locker.unlock();

        emit this->stateChanged(newState);

        switch (newState)
        {
            case Running:
                emit this->started();
                break;
            case Completed:
                emit this->completed();
                break;
            case Cancelled:
                emit this->cancelled();
                break;
            case Failed:
                emit this->failed(this->m_errorMessage);
                break;
            default:
                break;
        }

        if (newState == Completed || newState == Cancelled || newState == Failed)
            emit this->ended();
    }
}

void AsyncOperation::setError(const QString& message, const QStringList& details)
{
    QString resolvedMessage = message;
    QString resolvedShort;
    QStringList resolvedDetails = details;

    {
        QMutexLocker locker(&this->m_mutex);
        if (this->m_state == Cancelled)
            return;
        if (this->m_state == Running && this->wasCancelledWithConnection())
        {
            locker.unlock();
            this->markCancelled();
            return;
        }
        // A failed task that run() reports in its own words: keep the server's error for those that look for its code
        if (details.isEmpty() && !this->m_taskFailureMessage.isEmpty() && message.contains(this->m_taskFailureMessage))
        {
            resolvedDetails = this->m_taskFailure;
            resolvedShort = Failure(resolvedDetails).shortMessage();
        }
    }

    if (!details.isEmpty())
    {
        Failure failure(details);
        Failure::ParseRBACFailure(failure, this->m_connection, this->m_session);
        QString friendly = failure.message();
        if (!friendly.isEmpty())
            resolvedMessage = friendly;
        resolvedShort = failure.shortMessage();
    }

    if (resolvedMessage.isEmpty())
        resolvedMessage = message;

    bool shouldFail = false;
    {
        QMutexLocker locker(&this->m_mutex);
        this->m_errorMessage = resolvedMessage;
        this->m_shortErrorMessage = resolvedShort;
        this->m_errorDetails = resolvedDetails;
        shouldFail = (this->m_state == Running);
    }

    // Mark the action as failed when an error is set
    // This matches C# behavior where Exception property determines success/failure
    if (shouldFail)
    {
        this->setState(Failed);
    }
}

void AsyncOperation::clearError()
{
    QMutexLocker locker(&this->m_mutex);
    this->m_errorMessage.clear();
    this->m_shortErrorMessage.clear();
    this->m_errorDetails.clear();
}

// Session management
bool AsyncOperation::acquireSession()
{
    // C# AsyncAction.SetSessionByRole
    if (!this->m_session && this->needsSession())
    {
        ElevatedLogin login = this->m_presetLogin;
        QList<QSharedPointer<Role>> allowedRoles;
        if (login.username.isEmpty() && !Role::SessionCanPerform(this->m_connection, this->GetApiMethodsToRoleCheck(), &allowedRoles))
        {
            ElevatedLoginHandler handler;
            {
                QMutexLocker locker(&elevatedLoginHandlerMutex);
                handler = elevatedLoginHandler;
            }
            qInfo() << "AsyncOperation: The current role does not allow" << this->GetTitle() << "- allowed roles:" << Role::FriendlyList(allowedRoles);
            // Without a handler the server decides
            if (handler && !handler(allowedRoles, this->m_connection, this->GetTitle(), login))
            {
                this->onRefused();
                this->markCancelled();
                return false;
            }
        }

        this->m_session = this->createSession();
        if (this->m_session && login.sessionId.isEmpty() && !login.username.isEmpty())
        {
            XenAPI::Session fresh(this->m_session->GetConnection());
            if (!fresh.Login(login.username, login.password))
            {
                const QStringList description = fresh.GetLastErrorDescription();
                this->setError(description.isEmpty() ? fresh.GetLastError() : Failure(description).message(), description);
                this->auditLogFailure(this->m_errorMessage);
                this->destroySession();
                return false;
            }
            login.sessionId = fresh.GetSessionID();
            fresh.SetOwnsSessionToken(false); // Handed over
        }
        if (!login.sessionId.isEmpty())
        {
            if (!this->m_session)
            {
                // Sent by the session's connection, as in cancelRelatedTask()
                const XenAPI::Session* base = this->m_connection->GetSession();
                XenAPI::Session unused(base ? base->GetConnection() : this->m_connection.data());
                unused.AdoptLogin(login.sessionId, login.username, login.password, true);
                unused.Logout();
            } else
            {
                this->m_session->AdoptLogin(login.sessionId, login.username, login.password, true);
                QMutexLocker locker(&this->m_mutex);
                this->m_elevated = true;
            }
        }
        if (!this->m_session)
        {
            qCritical() << "[AsyncOperation] Failed to create session!";
            this->setError("Unable to acquire XenAPI session");
            this->setState(Failed);
            this->auditLogFailure(this->m_errorMessage);
            return false;
        }
    }

    if (this->IsCancelRequested())
    {
        // While the user was asked, for example
        this->destroySession();
        this->markCancelled();
        return false;
    }

    if (this->m_session)
    {
        QMutexLocker locker(&this->m_mutex);
        this->m_runningSessionId = this->m_session->GetSessionID();
    }
    return true;
}

XenAPI::Session* AsyncOperation::createSession()
{
    if (!this->m_connection)
    {
        return nullptr;
    }

    XenAPI::Session* baseSession = this->m_connection->GetSession();
    if (!baseSession || !baseSession->IsLoggedIn())
    {
        qWarning() << "AsyncOperation::createSession: Base session unavailable";
        return nullptr;
    }

    // Don't pass 'this' as parent - session will be created in worker thread
    // We manage lifetime manually via destroySession()
    XenAPI::Session* duplicate = XenAPI::Session::DuplicateSession(baseSession, nullptr);
    if (!duplicate)
    {
        qWarning() << "AsyncOperation::createSession: Failed to duplicate session";
        return nullptr;
    }

    this->m_ownsSession = true;
    return duplicate;
}

void AsyncOperation::destroySession()
{
    QMutexLocker locker(&this->m_mutex);
    if (!this->m_ownsSession)
        return;

    XenAPI::Session* session = this->m_session;
    this->m_session = nullptr;
    this->m_ownsSession = false;
    locker.unlock();

    deleteSession(session);
}

// Task polling
void AsyncOperation::pollToCompletion(const QString& taskRef, double start, double finish, bool suppressFailures)
{
    // Matches C# AsyncAction.PollToCompletion()
    // Null or empty task ref can happen during RBAC dry-run
    if (taskRef.isEmpty())
    {
        qDebug() << "AsyncOperation::pollToCompletion: Empty task reference (RBAC dry-run?)";
        return;
    }

    this->SetRelatedTaskRef(taskRef);
    SetResult(QString());
    bool cancelNow = false;
    {
        QMutexLocker locker(&this->m_mutex);
        this->m_taskFailure.clear();
        this->m_taskFailureMessage.clear();
        this->m_unreachableSince.invalidate();
        cancelNow = this->m_cancelRequested && this->m_state == Running; // Not what cleans up afterwards
    }
    // Cancel() had no task to cancel if it was called just before this one started
    if (cancelNow)
        this->cancelRelatedTask();

    // Tag task with our UUID for rehydration after reconnect
    tagTaskWithUuid(taskRef);

    QDateTime startTime = QDateTime::currentDateTime();
    int lastDebug = 0;
    qInfo() << "Started polling task" << taskRef;
    qDebug() << "Polling for action:" << GetDescription();

    try
    {
        while (!QThread::currentThread()->isInterruptionRequested())
        {
            // Log progress every 30 seconds
            qint64 elapsedSecs = startTime.secsTo(QDateTime::currentDateTime());
            int currDebug = static_cast<int>(elapsedSecs / 30);
            if (currDebug > lastDebug)
            {
                lastDebug = currDebug;
                qDebug() << "Polling for action:" << GetDescription();
            }

            try
            {
                if (this->pollTask(taskRef, start, finish, suppressFailures))
                {
                    break; // Task completed
                }
                if (this->m_unreachableSince.isValid())
                    checkUnreachable(this->m_connection, this->m_unreachableSince);
            } catch (const CancelledException&)
            {
                QMutexLocker locker(&this->m_mutex);
                if (suppressFailures && !this->m_cancelRequested)
                    break;
                throw;
            } catch (...)
            {
                if (suppressFailures)
                {
                    qDebug() << "Task polling failed but suppressFailures=true, breaking";
                    break;
                }
                throw; // Re-throw if not suppressing failures
            }

            QThread::msleep(this->TASK_POLL_INTERVAL_MS);
        }
    } catch (...)
    {
        // Make sure we clean up task even if polling throws
        this->destroyTask();
        throw; // Re-throw after cleanup
    }

    // Always destroy task when polling completes (matches C# finally block)
    this->destroyTask();
}

bool AsyncOperation::pollTask(const QString& taskRef, double start, double finish, bool suppressFailures)
{
    // Matches C# AsyncAction.Poll()
    if (taskRef.isEmpty())
    {
        qWarning() << "AsyncOperation::pollTask: Empty task reference";
        return true;
    }

    XenAPI::Session* session = this->GetSession();
    if (!session || !session->IsLoggedIn())
    {
        throw std::runtime_error("Not connected to XenServer");
    }

    // Create XenAPI instance to call task methods
    XenRpcAPI api(session);

    // Get task record
    QVariantMap taskRecord;
    try
    {
        QVariant recordVariant = api.GetTaskRecord(taskRef);
        taskRecord = recordVariant.toMap();
        this->m_unreachableSince.invalidate();
    } catch (const std::exception& e)
    {
        if (this->wasCancelledWithConnection())
            this->cancelRun();
        if (this->m_taskEndsConnection || isTaskGone(e))
        {
            qWarning() << "Task" << taskRef << "is finished:" << e.what();
            SetPercentComplete(static_cast<int>(finish));
            return true;
        }
        if (!isUnanswered(e))
            throw;

        // The server goes on with the task, and the next request opens a new connection
        qWarning() << "AsyncOperation::pollTask: No answer about task" << taskRef << ":" << e.what();
        if (!this->m_unreachableSince.isValid())
            this->m_unreachableSince.start();
        return false;
    }

    if (taskRecord.isEmpty())
    {
        if (this->wasCancelledWithConnection())
            this->cancelRun();
        // Task not found - might have been destroyed already
        qDebug() << "AsyncOperation::pollTask: Task" << taskRef << "not found (might be complete)";
        SetPercentComplete(static_cast<int>(finish));
        return true;
    }

    // Get task progress and status
    double taskProgress = taskRecord.value("progress", 0.0).toDouble();
    QString status = taskRecord.value("status", "pending").toString();

    // Update percent complete
    int currentPercent = static_cast<int>(start + taskProgress * (finish - start));
    SetPercentComplete(currentPercent);

    // Check task status
    if (status == "success")
    {
        qDebug() << "AsyncOperation::pollTask: Task" << taskRef << "completed successfully";
        SetPercentComplete(static_cast<int>(finish));

        // Get result if available
        QVariant resultVariant = taskRecord.value("result");
        if (!resultVariant.isNull())
        {
            QString resultStr = resultVariant.toString();

            // Task results returned by XenServer may be XML-RPC fragments stored as strings.
            // Common forms:
            //   "<value><string>OpaqueRef:xxx</string></value>"
            //   "<value />"  (empty — e.g. VM.start)
            //   "OpaqueRef:xxx"  (plain, already extracted by caller)
            //
            // We iteratively strip outer <value> and <string> wrappers until we reach a
            // plain string, an array, or an empty result.
            auto stripOneWrapper = [](const QString& s, const QString& tag) -> QString
            {
                const QString open  = QString("<%1>").arg(tag);
                const QString close = QString("</%1>").arg(tag);
                const int start = s.indexOf(open);
                const int end   = s.lastIndexOf(close);
                if (start >= 0 && end > start)
                    return s.mid(start + open.length(), end - start - open.length()).trimmed();
                return s;
            };

            // Strip up to two levels of wrapping: <value><string>ref</string></value>
            for (int pass = 0; pass < 4; ++pass)
            {
                const QString stripped = stripOneWrapper(resultStr, "value");
                if (stripped != resultStr) { resultStr = stripped.trimmed(); continue; }
                const QString strippedS = stripOneWrapper(resultStr, "string");
                if (strippedS != resultStr) { resultStr = strippedS.trimmed(); continue; }
                break; // nothing more to unwrap
            }

            // Self-closing <value /> means empty result — keep as empty string
            if (resultStr == "<value />" || resultStr == "<value/>")
                resultStr.clear();

            SetResult(resultStr);
        }

        return true;
    } else if (status == "failure")
    {
        qWarning() << "AsyncOperation::pollTask: Task" << taskRef << "failed";

        if (suppressFailures)
        {
            qDebug() << "AsyncOperation::pollTask: suppressing task failure for" << taskRef;
            SetPercentComplete(static_cast<int>(finish));
            return true;
        }

        // Get error info from task record
        QStringList errorInfo;
        QVariantList errorList = taskRecord.value("error_info").toList();
        for (const QVariant& error : errorList)
        {
            errorInfo.append(error.toString());
        }

        SetResult(QString());
        if (errorInfo.value(0) == Failure::HANDLE_INVALID && errorInfo.value(1) == "task")
        {
            SetPercentComplete(static_cast<int>(finish));
            return true;
        }

        if (errorInfo.isEmpty())
            errorInfo << "Unknown error";
        Failure failure(errorInfo);
        Failure::ParseRBACFailure(failure, this->m_connection, session);
        {
            QMutexLocker locker(&this->m_mutex);
            this->m_taskFailure = errorInfo;
            this->m_taskFailureMessage = failure.message();
        }
        throw failure;
    } else if (status == "cancelled")
    {
        qDebug() << "AsyncOperation::pollTask: Task" << taskRef << "was cancelled";
        SetResult(QString());
        this->cancelRun();
    } else if (status == "pending")
    {
        // Task still running
        return false;
    } else
    {
        qWarning() << "AsyncOperation::pollTask: Unknown task status:" << status;
        return false;
    }
}

bool AsyncOperation::isTaskGone(const std::exception& error)
{
    const Failure* failure = dynamic_cast<const Failure*>(&error);
    return failure && failure->errorCode() == Failure::HANDLE_INVALID && failure->errorDescription().value(1) == "task";
}

bool AsyncOperation::isUnanswered(const std::exception& error)
{
    const Failure* failure = dynamic_cast<const Failure*>(&error);
    return !failure || failure->errorCode() == "TRANSPORT_ERROR"; // ConnectionWorker's
}

void AsyncOperation::checkUnreachable(const XenConnection* connection, const QElapsedTimer& since)
{
    // C# DoWithSessionRetry
    const bool lost = connection && !connection->IsConnected() && !connection->GetExpectDisruption();
    if (lost || since.elapsed() >= TASK_UNREACHABLE_MS)
        throw std::runtime_error(tr("The connection to the server was lost. The operation may still be running there, or be finished.").toStdString());
}

void AsyncOperation::destroyTask()
{
    // Matches C# AsyncAction.DestroyTask()
    // Null or empty task ref can happen during RBAC dry-run
    QString taskRef = GetRelatedTaskRef();

    XenAPI::Session* sess = GetSession();
    if (!sess || !sess->IsLoggedIn() || taskRef.isEmpty())
    {
        // Clear task ref even if we can't destroy it
        if (!taskRef.isEmpty())
        {
            this->SetRelatedTaskRef(QString());
        }
        return;
    }

    try
    {
        // Remove our UUID from task before destroying
        removeUuidFromTask(taskRef);

        // Destroy the task on the server
        XenRpcAPI api(sess);
        bool destroyed = api.DestroyTask(taskRef);

        if (destroyed)
        {
            qDebug() << "Successfully destroyed task" << taskRef;
        } else
        {
            qDebug() << "Failed to destroy task" << taskRef << "(might already be destroyed)";
        }
    } catch (...)
    {
        // Task might already be destroyed or HANDLE_INVALID - not critical
        qDebug() << "Exception destroying task" << taskRef << "(task might be invalid)";
    }

    // Always clear task reference
    this->SetRelatedTaskRef(QString());
}

void AsyncOperation::destroyUnstartedTask(const QString& taskRef)
{
    this->SetRelatedTaskRef(taskRef);
    try
    {
        this->pollTask(taskRef, this->GetPercentComplete(), this->GetPercentComplete());
    } catch (...)
    {
        this->destroyTask();
        throw;
    }
    this->destroyTask();
}

QStringList AsyncOperation::lastTaskFailure() const
{
    QMutexLocker locker(&this->m_mutex);
    return this->m_taskFailure;
}

void AsyncOperation::cancelRun()
{
    this->markCancelled();
    throw CancelledException();
}

void AsyncOperation::checkCancelled()
{
    if (this->IsCancelRequested())
        this->cancelRun();
}

void AsyncOperation::markCancelled()
{
    if (this->GetState() != Running)
        return;
    this->setState(Cancelled);
    this->auditLogCancelled();
}

bool AsyncOperation::wasCancelledWithConnection() const
{
    QMutexLocker locker(&this->m_mutex);
    return this->m_cancelRequested && this->m_connection && !this->m_connection->IsConnected();
}

void AsyncOperation::cancelRelatedTask()
{
    // Matches C# CancellingAction.CancelRelatedTask()
    // The operation's own session belongs to the worker thread, which deletes it when it
    // finishes, so the task is cancelled through the connection's session

    QString taskRef = GetRelatedTaskRef();
    if (taskRef.isEmpty())
    {
        return;
    }

    XenConnection* conn = GetConnection();
    if (!conn || !conn->IsConnected())
    {
        qDebug() << "AsyncOperation::cancelRelatedTask: No connection available";
        return;
    }

    XenAPI::Session* sess = conn->GetSession();
    if (!sess || !sess->IsLoggedIn())
    {
        qDebug() << "AsyncOperation::cancelRelatedTask: No session available";
        return;
    }

    // Another user's task can only be cancelled with their login
    XenAPI::Session elevated(sess->GetConnection()); // A connection made by BeginConnect() can't send itself
    {
        QMutexLocker locker(&this->m_mutex);
        if (!this->m_runningSessionId.isEmpty() && this->m_runningSessionId != sess->GetSessionID())
        {
            elevated.AdoptLogin(this->m_runningSessionId, QString(), QString(), false);
            sess = &elevated;
        }
    }

    try
    {
        XenRpcAPI api(sess);
        bool cancelled = api.CancelTask(taskRef);

        if (cancelled)
        {
            qDebug() << "Successfully cancelled task" << taskRef;
        } else
        {
            qDebug() << "Failed to cancel task" << taskRef;
        }
    } catch (...)
    {
        // Task might already be finished or invalid - not critical
        qDebug() << "Exception cancelling task" << taskRef << "(task might be finished)";
    }
}

void AsyncOperation::tagTaskWithUuid(const QString& taskRef)
{
    if (taskRef.isEmpty() || m_operationUuid.isEmpty())
        return;

    XenAPI::Session* sess = GetSession();
    if (!sess || !sess->IsLoggedIn())
        return;

    XenRpcAPI api(sess);

    try
    {
        // Remove old UUID if exists
        api.RemoveFromTaskOtherConfig(taskRef, "XenAdminQtUUID");

        // Add our UUID to task.other_config
        api.AddToTaskOtherConfig(taskRef, "XenAdminQtUUID", m_operationUuid);

        qDebug() << "Tagged task" << taskRef << "with UUID" << m_operationUuid;
    } catch (...)
    {
        // RBAC permission denied - read-only user can't modify other_config
        // Just ignore - not critical
        qDebug() << "Could not tag task with UUID (permission denied)";
    }
}

void AsyncOperation::removeUuidFromTask(const QString& taskRef)
{
    if (taskRef.isEmpty())
        return;

    XenAPI::Session* sess = GetSession();
    if (!sess || !sess->IsLoggedIn())
        return;

    XenRpcAPI api(sess);

    try
    {
        api.RemoveFromTaskOtherConfig(taskRef, "XenAdminQtUUID");
        qDebug() << "Removed UUID from task" << taskRef;
    } catch (...)
    {
        // Permission denied or task already destroyed - ignore
    }
}

// Audit logging
void AsyncOperation::auditLogSuccess()
{
    qDebug() << "Operation completed successfully:" << this->m_title;
}

void AsyncOperation::auditLogCancelled()
{
    qDebug() << "Operation cancelled:" << this->m_title;
}

void AsyncOperation::auditLogFailure(const QString& error)
{
    if (this->IsCancelled())
        return;
    qWarning() << "Operation failed:" << this->m_title << "Error:" << error;
}

// Thread-safe property setters
void AsyncOperation::setTitleSafe(const QString& title)
{
    // Use QMetaObject::invokeMethod to safely call setTitle from any thread
    QMetaObject::invokeMethod(this, "setTitle", Qt::QueuedConnection,
                              Q_ARG(QString, title));
}

void AsyncOperation::setDescriptionSafe(const QString& description)
{
    QMetaObject::invokeMethod(this, "setDescription", Qt::QueuedConnection,
                              Q_ARG(QString, description));
}

void AsyncOperation::setPercentCompleteSafe(int percent)
{
    QMetaObject::invokeMethod(this, "setPercentComplete", Qt::QueuedConnection,
                              Q_ARG(int, percent));
}

// AppliesTo helper - automatically adds object refs (matches C# SetAppliesTo)
void AsyncOperation::setAppliesToFromObject(QSharedPointer<XenObject> xenObject)
{
    if (!xenObject)
        return;

    // Check object type and call appropriate setter
    if (QSharedPointer<Pool> pool = qSharedPointerDynamicCast<Pool>(xenObject))
    {
        SetPool(pool);
    } else if (QSharedPointer<Host> host = qSharedPointerDynamicCast<Host>(xenObject))
    {
        SetHost(host);
    } else if (QSharedPointer<VM> vm = qSharedPointerDynamicCast<VM>(xenObject))
    {
        // Check if it's a template
        if (vm->IsTemplate())
        {
            SetTemplate(vm);
        } else
        {
            SetVM(vm);
        }
    } else if (QSharedPointer<SR> sr = qSharedPointerDynamicCast<SR>(xenObject))
    {
        SetSR(sr);
    } else
    {
        qWarning() << "AsyncOperation::setAppliesToFromObject: Unknown object type"
                   << xenObject->metaObject()->className();
    }
}

// Cleanup for shutdown/reconnect - removes UUID from task.other_config
// Matches C# AsyncAction.PrepareForEventReloadAfterRestart()
void AsyncOperation::PrepareForEventReloadAfterRestart()
{
    if (!m_relatedTaskRef.isEmpty() && !m_operationUuid.isEmpty())
    {
        qDebug() << "AsyncOperation::prepareForEventReloadAfterRestart: Removing UUID from task" << m_relatedTaskRef;
        removeUuidFromTask(m_relatedTaskRef);
    }
}
