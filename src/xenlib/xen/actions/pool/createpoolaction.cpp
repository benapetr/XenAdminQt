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

#include "createpoolaction.h"
#include "addhosttopoolaction.h"
#include "../../network/connection.h"
#include "../../network/connectionsmanager.h"
#include "../../session.h"
#include "../../xenapi/xenapi_Pool.h"
#include "../../xenapi/xenapi_Task.h"
#include "../../api.h"
#include "../../host.h"
#include "../../pooljoinrules.h"
#include "../../../xencache.h"
#include <memory>
#include <vector>
#include <stdexcept>
#include <QDateTime>
#include <QDebug>
#include <QElapsedTimer>
#include <QThread>

CreatePoolAction::CreatePoolAction(XenConnection* coordinatorConnection,
                                   QSharedPointer<Host> coordinator,
                                   const QList<XenConnection*>& memberConnections,
                                   const QList<QSharedPointer<Host>>& members,
                                   const QString& name,
                                   const QString& description,
                                   QObject* parent)
    : AsyncOperation(coordinatorConnection,
                     QString("Creating pool: %1").arg(name),
                     "Creating new pool",
                     parent),
      m_coordinatorConnection(coordinatorConnection),
      m_coordinator(coordinator),
      m_memberConnections(memberConnections),
      m_members(members),
      m_name(name),
      m_description(description)
{
    // RBAC dependencies (matches C# CreatePoolAction)
    this->AddApiMethodToRoleCheck("pool.set_name_label");
    this->AddApiMethodToRoleCheck("pool.set_name_description");
    this->AddApiMethodToRoleCheck("pool.set_other_config");
    this->AddApiMethodToRoleCheck("pool.add_to_other_config");
    this->AddApiMethodToRoleCheck("pool.set_gui_config");
    this->AddApiMethodToRoleCheck("pool.add_to_gui_config");
    this->AddApiMethodToRoleCheck("pool.set_default_SR");
    this->AddApiMethodToRoleCheck("pool.set_suspend_image_SR");
    this->AddApiMethodToRoleCheck("pool.set_crash_dump_SR");
    this->AddApiMethodToRoleCheck("pool.remove_from_other_config");
    this->AddApiMethodToRoleCheck("pool.remove_tags");
    this->AddApiMethodToRoleCheck("pool.set_wlb_enabled");
    this->AddApiMethodToRoleCheck("pool.set_wlb_verify_cert");
    this->AddApiMethodToRoleCheck("pool.join");
}

void CreatePoolAction::run()
{
    try
    {
        this->SetPercentComplete(0);
        this->SetDescription("Creating pool...");

        // Get pool reference from cache
        // There should be one pool reference for a standalone coordinator
        QStringList poolRefs = this->m_coordinatorConnection->GetCache()->GetAllRefs(XenObjectType::Pool);
        if (poolRefs.isEmpty())
        {
            throw std::runtime_error("No pool found on coordinator");
        }
        QString poolRef = poolRefs.first();

        // xapi refuses a server whose configuration differs from the coordinator's
        this->fixAd();

        this->SetPercentComplete(10);
        this->SetDescription("Setting pool name and description...");

        // Set pool name and description on the coordinator
        XenAPI::Pool::set_name_label(this->GetSession(), poolRef, this->m_name);
        XenAPI::Pool::set_name_description(this->GetSession(), poolRef, this->m_description);

        AddHostToPoolAction::ClearNonSharedSrs(this->m_coordinatorConnection, this->GetSession());

        this->SetPercentComplete(20);

        // If no members to add, we're done
        if (this->m_members.isEmpty())
        {
            this->SetDescription("Pool created successfully");
            return;
        }

        // Add each member sequentially
        // Progress: 20% done, 80% remaining for members
        double progressPerMember = 80.0 / this->m_members.size();

        auto pollTaskWithSession = [this](XenConnection* connection,
                                          XenAPI::Session* session,
                                          const QString& taskRef,
                                          double start,
                                          double finish) -> bool
        {
            if (!session || taskRef.isEmpty())
                return false;

            XenRpcAPI api(session);
            QDateTime startTime = QDateTime::currentDateTime();
            int lastDebug = 0;
            bool cancelSent = false;
            QElapsedTimer unreachable;
            qInfo() << "Started polling task" << taskRef;

            constexpr int kTaskPollIntervalMs = 900;
            while (!QThread::currentThread()->isInterruptionRequested())
            {
                qint64 elapsedSecs = startTime.secsTo(QDateTime::currentDateTime());
                int currDebug = static_cast<int>(elapsedSecs / 30);
                if (currDebug > lastDebug)
                {
                    lastDebug = currDebug;
                    qDebug() << "Polling for action:" << GetDescription();
                }

                // The task is the member's, so Cancel() can't cancel it through the coordinator. If the member doesn't
                // stop, it still joins, and this has to wait for it.
                if (!cancelSent && this->IsCancelRequested())
                {
                    cancelSent = true;
                    try
                    {
                        api.CancelTask(taskRef);
                    } catch (const std::exception& e)
                    {
                        qDebug() << "CreatePoolAction: The join could not be cancelled:" << e.what();
                    }
                }

                QVariantMap taskRecord;
                try
                {
                    QVariant recordVariant = api.GetTaskRecord(taskRef);
                    taskRecord = recordVariant.toMap();
                    unreachable.invalidate();
                } catch (const std::exception& e)
                {
                    if (isTaskGone(e))
                    {
                        qWarning() << "Invalid task handle" << taskRef << "- task is finished";
                        SetPercentComplete(static_cast<int>(finish));
                        return true;
                    }
                    if (!isUnanswered(e))
                        throw;
                    qWarning() << "CreatePoolAction: No answer about task" << taskRef << ":" << e.what();
                    if (!unreachable.isValid())
                        unreachable.start();
                    checkUnreachable(connection, unreachable);
                    QThread::msleep(kTaskPollIntervalMs);
                    continue;
                }

                if (taskRecord.isEmpty())
                {
                    qDebug() << "CreatePoolAction: Task" << taskRef << "not found (might be complete)";
                    SetPercentComplete(static_cast<int>(finish));
                    return true;
                }

                const double taskProgress = taskRecord.value("progress", 0.0).toDouble();
                const QString status = taskRecord.value("status", "pending").toString();
                const int currentPercent = static_cast<int>(start + taskProgress * (finish - start));
                SetPercentComplete(currentPercent);

                if (status == "success")
                {
                    SetPercentComplete(static_cast<int>(finish));
                    return true;
                }
                if (status == "failure")
                {
                    QStringList errorInfo;
                    const QVariantList errorList = taskRecord.value("error_info").toList();
                    for (const QVariant& error : errorList)
                        errorInfo.append(error.toString());

                    const QString errorMsg = errorInfo.isEmpty() ? "Unknown error" : errorInfo.first();
                    setError(errorMsg, errorInfo);
                    return false;
                }
                if (status == "cancelled")
                    this->cancelRun();

                QThread::msleep(kTaskPollIntervalMs);
            }

            return false;
        };

        for (int i = 0; i < this->m_members.size(); ++i)
        {
            this->checkCancelled();

            XenConnection* memberConnection = this->m_memberConnections.at(i);

            int progressStart = 20 + static_cast<int>(i * progressPerMember);
            int progressEnd = 20 + static_cast<int>((i + 1) * progressPerMember);

            SetDescription(QString("Adding member %1 of %2...").arg(i + 1).arg(m_members.size()));

            // As in C#, not from the session: that has the password of the login, which may have been changed since
            const QString coordinatorAddress = this->m_coordinatorConnection->GetHostname();
            const QString username = this->m_coordinatorConnection->GetUsername();
            const QString password = this->m_coordinatorConnection->GetPassword();

            // Call Pool.async_join from the member's session (matches C# NewSession)
            if (!memberConnection)
                throw std::runtime_error("Member connection is null");

            XenAPI::Session* baseMemberSession = memberConnection->GetSession();
            if (!baseMemberSession || !baseMemberSession->IsLoggedIn())
                throw std::runtime_error("Member connection has no active session");

            const std::unique_ptr<XenAPI::Session> memberSession(XenAPI::Session::DuplicateSession(baseMemberSession, nullptr));
            if (!memberSession)
                throw std::runtime_error("Failed to create member session");

            QString taskRef;
            const auto removeTask = [&memberSession, &taskRef]()
            {
                if (taskRef.isEmpty())
                    return;
                try
                {
                    XenAPI::Task::Destroy(memberSession.get(), taskRef);
                } catch (const std::exception& e)
                {
                    // Doesn't matter: a server that has joined resets its database and restarts anyway
                    qDebug() << "CreatePoolAction: The task could not be removed:" << e.what();
                }
            };
            try
            {
                taskRef = XenAPI::Pool::async_join(memberSession.get(),
                                                   coordinatorAddress, username, password);

                if (!pollTaskWithSession(memberConnection, memberSession.get(), taskRef, progressStart, progressEnd))
                    throw std::runtime_error("Pool join task failed");
            }
            catch (...)
            {
                removeTask();
                throw;
            }
            removeTask();

            SetDescription(QString("Member %1 of %2 joined successfully").arg(i + 1).arg(m_members.size()));

            // C#: drop the member's own connection, it is now reached through the pool
            // (EndConnect + ConnectionsManager.ClearCacheAndRemoveConnection). Connections
            // belong to the GUI thread.
            QMetaObject::invokeMethod(memberConnection, [memberConnection]()
            {
                memberConnection->EndConnect(true, false);
                Xen::ConnectionsManager::instance()->RemoveConnection(memberConnection);
                memberConnection->deleteLater();
            }, Qt::BlockingQueuedConnection);
            this->m_memberConnections[i] = nullptr;
        }

        SetDescription("Pool created successfully");

    } catch (const std::exception& e)
    {
        if (IsCancelled())
        {
            SetDescription("Pool creation cancelled");
        } else
        {
            setError(QString("Failed to create pool: %1").arg(e.what()));
        }
    }
}

void CreatePoolAction::fixAd()
{
    std::vector<std::unique_ptr<XenAPI::Session>> sessions;
    QList<QPair<XenAPI::Session*, XenConnection*>> servers;
    for (int i = 0; i < this->m_members.size(); ++i)
    {
        if (PoolJoinRules::CompatibleAdConfig(this->m_members.at(i), this->m_coordinator, false))
            continue;
        XenConnection* connection = this->m_memberConnections.at(i);
        XenAPI::Session* session = connection ? connection->GetSession() : nullptr;
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Member connection has no active session");
        sessions.emplace_back(XenAPI::Session::DuplicateSession(session, nullptr));
        if (!sessions.back())
            throw std::runtime_error("Failed to create member session");
        servers.append({sessions.back().get(), connection});
    }
    if (servers.isEmpty() || !this->m_adPrompt)
        return;

    this->SetDescription(tr("Enabling Active Directory Authentication"));
    if (!EnableAdAction::EnableForPool(this->m_coordinator->ExternalAuthServiceName(), servers, this->m_adPrompt))
        this->cancelRun();
}
