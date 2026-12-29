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

#ifndef ASYNCOPERATION_H
#define ASYNCOPERATION_H

#include "../xenlib_global.h"
#include <QtCore/QElapsedTimer>
#include <QtCore/QObject>
#include <QtCore/QThread>
#include <QtCore/QString>
#include <QtCore/QDateTime>
#include <QtCore/QStringList>
#include <QtCore/QMutex>
#include <QtCore/QWaitCondition>
#include <QtCore/QPointer>
#include <QtCore/QTimer>
#include <functional>
#include <stdexcept>
#include <memory>

namespace XenAPI
{
    class Session;
}

class XenObject;
class XenConnection;
class Pool;
class Role;
class Host;
class VM;
class SR;
class NetworkingActionHelpers; // Forward declaration for friend access

class XENLIB_EXPORT AsyncOperation : public QObject
{
    Q_OBJECT
    friend class NetworkingActionHelpers; // Allow access to pollToCompletion

    public:
        enum OperationState
        {
            NotStarted,
            Running,
            Completed,
            Cancelled,
            Failed
        };
        Q_ENUM(OperationState)

        //! Ends run() of an operation that was cancelled. The state is Cancelled already.
        class CancelledException : public std::runtime_error
        {
            public:
                CancelledException() : std::runtime_error("Cancelled") {}
        };

        //! The login of a user whose role allows what the connection's user may not do (C# SudoElevationResult)
        struct ElevatedLogin
        {
            QString username;
            QString password;
            QString sessionId;
        };

        //! C# IXenAdminConfigProvider.ElevatedSessionDelegate: asks for a user with one of these roles. It runs on
        //! the thread that runs the operation, and returns false if the user declined, which cancels the operation.
        using ElevatedLoginHandler = std::function<bool(const QList<QSharedPointer<Role>>& allowedRoles, XenConnection* connection,
                                                        const QString& title, ElevatedLogin& login)>;
        static void SetElevatedLoginHandler(const ElevatedLoginHandler& handler);

        static int GetTotalActionsCount() { return AsyncOperation::totalActions; }

        explicit AsyncOperation(XenConnection* connection, const QString& title, const QString& description = QString(), QObject* parent = nullptr);
        explicit AsyncOperation(XenConnection* connection, const QString& title, const QString& description, bool suppressHistory, QObject* parent = nullptr);
        explicit AsyncOperation(const QString& title, const QString& description = QString(), QObject* parent = nullptr);
        explicit AsyncOperation(const QString& title, const QString& description, bool suppressHistory, QObject* parent = nullptr);
        virtual ~AsyncOperation();

        // Core properties
        QString GetTitle() const;
        void SetTitle(const QString& title);

        QString GetDescription() const;
        void SetDescription(const QString& description);

        XenConnection* GetConnection() const;
        void SetConnection(XenConnection* connection);

        XenAPI::Session* GetSession() const;

        // Progress tracking
        int GetPercentComplete() const;
        void SetPercentComplete(int percent);

        // State management
        OperationState GetState() const;
        bool IsRunning() const;
        bool IsCompleted() const;
        bool IsCancelled() const;
        bool IsFailed() const;

        // Error handling
        QString GetErrorMessage() const;
        QString GetShortErrorMessage() const;
        QStringList GetErrorDetails() const;
        bool HasError() const;

        // Cancellation
        //! False once it has been cancelled, too
        bool CanCancel() const;
        //! Someone wants the operation to end, or it was cancelled already. That it was cancelled, IsCancelled(), is
        //! only known once run() has stopped because of this; until then it may still complete or fail.
        bool IsCancelRequested() const;
        void SetCanCancel(bool canCancel);

        // Result
        QString GetResult() const;
        void SetResult(const QString& result);

        // Timing
        QDateTime GetStartTime() const;
        QDateTime GetEndTime() const;
        qint64 GetElapsedTime() const; // in milliseconds

        // RBAC (Role-Based Access Control) support
        //! The calls the operation makes, "Object.method". Before it runs, the roles of the connection's user are
        //! checked against them, and if those are not enough, the user is asked for another login. An operation that
        //! gets its session from the caller is not checked.
        virtual QStringList GetApiMethodsToRoleCheck() const;
        //! Run with this login, which the user gave for several operations at once, instead of checking the role and
        //! asking again. The session, if there is one, is used up; without one the operation logs in by itself.
        //! To be called before the operation is started. (C# RunAsync(SudoElevationResult))
        void SetElevatedLogin(const ElevatedLogin& login);
        //! The operation runs with another login than the connection
        bool IsElevated() const;
        void AddApiMethodToRoleCheck(const QString& method);
        //! A call that only changes this key of a map (C# RbacMethodList.AddWithKey)
        void AddApiMethodToRoleCheck(const QString& method, const QString& key);

        // Task management (for XenAPI tasks)
        QString GetRelatedTaskRef() const;
        void SetRelatedTaskRef(const QString& taskRef);

        // Operation UUID (for task rehydration after reconnect)
        QString GetOperationUUID() const;
        void SetOperationUUID(const QString& uuid);

        // Cleanup for shutdown/reconnect - removes UUID from task.other_config
        void PrepareForEventReloadAfterRestart();

        // Object context (matches C# ActionBase Pool/Host/VM/SR/Template properties)
        QSharedPointer<Pool> GetPool() const;
        void SetPool(QSharedPointer<Pool> pool);

        QSharedPointer<Host> GetHost() const;
        void SetHost(QSharedPointer<Host> host);

        QSharedPointer<VM> GetVM() const;
        void SetVM(QSharedPointer<VM> vm);

        QSharedPointer<SR> GetSR() const;
        void SetSR(QSharedPointer<SR> sr);

        QSharedPointer<VM> GetTemplate() const;
        void SetTemplate(QSharedPointer<VM> vmTemplate);

        // GetAppliesToList list - all object refs this operation applies to
        QStringList GetAppliesToList() const;
        void AddAppliesTo(const QString& opaqueRef);
        void ClearAppliesTo();

        // History suppression (for internal/composite operations)
        bool SuppressHistory() const;

        // Safe exit flag (can XenCenter exit while this operation is running?)
        bool IsSafeToExit() const;
        void SetSafeToExit(bool safe);

    public slots:
        // Execution control
        virtual void RunAsync();
        virtual void RunAsync(bool autoDelete);
        virtual void RunSync(XenAPI::Session* session = nullptr);
        //! Asks the operation to stop: cancels the task that it waits for, and run() stops at the next step that
        //! checks for it
        virtual void Cancel();

        //! Marks an operation that is never going to be started as cancelled, so that whoever waits for it hears about it
        void Skip();

    signals:
        // State change signals
        void started();
        void progressChanged(int percent);
        void completed();
        void cancelled();
        void failed(const QString& error);
        //! Follows completed(), cancelled() or failed() (C# Completed). If it failed, run() may not have returned yet.
        void ended();
        void stateChanged(AsyncOperation::OperationState state);

        // Progress detail signals
        void titleChanged(const QString& title);
        void descriptionChanged(const QString& description);

    protected:
        // Virtual methods to be implemented by subclasses
        virtual void run() = 0;

        //! False if run() can do without a session, because the operation was made without a connection
        virtual bool needsSession() const { return true; }
        virtual void onCancel()
        {
        }

        //! The user did not log in as someone who may do this; run() is not called
        virtual void onRefused()
        {
        }

        // Helper methods for subclasses
        void setState(OperationState newState);
        void setError(const QString& message, const QStringList& details = QStringList());
        void clearError();

        //! Puts off deleteLater() until the thread that runs the operation is done with it
        bool event(QEvent* event) override;

        // Session management
        XenAPI::Session* createSession();
        void destroySession();

        // Task polling (for XenAPI async calls)
        //! Waits for a task. If it fails or is cancelled, this throws a Failure or a CancelledException, as in C#,
        //! so that nothing is done that relies on it; unless failures are suppressed.
        void pollToCompletion(const QString& taskRef, double start = 0, double finish = 100, bool suppressFailures = false);
        bool pollTask(const QString& taskRef, double start, double finish, bool suppressFailures = false);
        //! Whether the server no longer knows the task, which is so once it is finished and removed
        static bool isTaskGone(const std::exception& error);
        //! Whether the server gave no answer, so that nothing is known about the task
        static bool isUnanswered(const std::exception& error);
        //! Throws if there is no use in asking for a task any more, because the server didn't answer for too long
        static void checkUnreachable(const XenConnection* connection, const QElapsedTimer& since);
        //! For a task that makes the server unreachable, for example its restart: it is finished if there is no answer
        void setTaskEndsConnection(bool ends) { this->m_taskEndsConnection = ends; }
        void destroyTask();
        //! For a transfer that the server didn't accept: only the server's transfer code ends its task, so polling the task
        //! would never end. If the server gave a reason in the task, this throws it.
        void destroyUnstartedTask(const QString& taskRef);
        //! What the server said about the last task that failed, starting with the error code
        QStringList lastTaskFailure() const;

        //! Marks the operation as cancelled and leaves run()
        [[noreturn]] void cancelRun();
        //! Leaves run() if someone wants the operation to be cancelled. To be called between steps, where it is all
        //! right to stop.
        void checkCancelled();

        // Task cancellation (matches C# CancellingAction.CancelRelatedTask)
        virtual void cancelRelatedTask();

        // Task tagging (for rehydration after reconnect)
        void tagTaskWithUuid(const QString& taskRef);
        void removeUuidFromTask(const QString& taskRef);

        // Audit logging
        void auditLogSuccess();
        void auditLogCancelled();
        void auditLogFailure(const QString& error);

        // Thread-safe property access
        void setTitleSafe(const QString& title);
        void setDescriptionSafe(const QString& description);
        void setPercentCompleteSafe(int percent);

        // AppliesTo helper - automatically adds object refs (matches C# SetAppliesTo)
        void setAppliesToFromObject(QSharedPointer<XenObject> xenObject);

        QPointer<XenConnection> m_connection;

        // Most of async ops are actions that are run by commands async which makes them hard to manage from memory perspective
        // parenting them to command leads to segfaults because command is usually deleted earlier than async op it launched

       // parenting them to anything persistent leads to memory leaks, so we can run these with auto delete which means the op
       // will delete itself once it's finished
        bool m_autoDelete = false;

    private:
        //! Adds the connection's pool (or the standalone server's pool-of-one); m_mutex must be held
        void appendPoolOfOne(XenConnection* connection);

        static const int TASK_POLL_INTERVAL_MS = 900;
        static const int TASK_UNREACHABLE_MS = 60000;
        QElapsedTimer m_unreachableSince; //!< Set while the server doesn't answer about the task. Only for the thread of run().
        bool m_taskEndsConnection = false;
        static const int DEFAULT_TIMEOUT_MS = 300000; // 5 minutes
        static int totalActions;

        // Worker thread management
        void runOnWorkerThread();

        //! Sets the session to run with, unless there is one already. If that is not possible, or the user
        //! is not allowed to run the operation, this ends it and returns false.
        bool acquireSession();

        //! Shared with the thread that runs the operation, which may outlive the operation by a moment
        struct RunGuard
        {
            QMutex mutex;
            bool running = false;
            bool deleteWhenDone = false;
        };

        void beginRun();
        void endRun();

        //! Sets the state of an operation that ends because it was cancelled, if that hasn't been done
        void markCancelled();
        //! The user disconnected, or the connection was lost: errors that follow are not worth reporting
        bool wasCancelledWithConnection() const;

        // Private data
        QString m_title;
        QString m_description;
        QPointer<XenAPI::Session> m_session;
        int m_percentComplete = 0;
        OperationState m_state;
        QString m_errorMessage;
        QString m_shortErrorMessage;
        QStringList m_errorDetails;
        QStringList m_taskFailure;
        QString m_taskFailureMessage;
        bool m_canCancel = true;
        bool m_cancelRequested = false;
        QString m_result;
        QDateTime m_startTime;
        QDateTime m_endTime;
        QStringList m_apiMethodsToRoleCheck;
        QString m_relatedTaskRef;
        QString m_operationUuid; ///< UUID for task rehydration (XenAdminQtUUID)
        bool m_suppressHistory = false;
        bool m_safeToExit;

        // Object context (C# ActionBase equivalents)
        // TODO we can probably use single shared pointer for XenObject here instead
        QSharedPointer<Pool> m_pool;
        QSharedPointer<Host> m_host;
        QSharedPointer<VM> m_vm;
        QSharedPointer<SR> m_sr;
        QSharedPointer<VM> m_vmTemplate;
        QStringList m_appliesTo;

        // Thread management
        mutable QRecursiveMutex m_mutex;
        QWaitCondition m_waitCondition;
        bool m_syncExecution = false;

        // Session ownership
        bool m_ownsSession = false;
        bool m_elevated = false;
        ElevatedLogin m_presetLogin;
        QString m_runningSessionId; //!< Kept for Cancel(), which can't use the session itself

        const std::shared_ptr<RunGuard> m_runGuard = std::make_shared<RunGuard>();
};

Q_DECLARE_METATYPE(AsyncOperation::OperationState)

#endif // ASYNCOPERATION_H
