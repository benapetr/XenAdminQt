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

#include "evacuatehostaction.h"
#include "../../network/connection.h"
#include "../../session.h"
#include "../../pool.h"
#include "../../vm.h"
#include "../../xenapi/xenapi_Host.h"
#include "../../xenapi/xenapi_Pool.h"
#include "../../xenapi/xenapi_VM.h"
#include "../../../xencache.h"
#include "../../failure.h"
#include "hostpoweronaction.h"
#include <QDebug>
#include <QThread>

namespace
{
    constexpr int kRecToHost = 1;

    bool isWlbEnabled(const QSharedPointer<Pool>& pool)
    {
        return pool && pool->IsWLBEnabled() && !pool->WLBUrl().isEmpty();
    }

    QSharedPointer<Host> findHostByUuid(XenConnection* connection, const QString& uuid)
    {
        if (!connection || !connection->GetCache())
            return QSharedPointer<Host>();

        const QList<QSharedPointer<Host>> hosts = connection->GetCache()->GetAll<Host>(XenObjectType::Host);
        for (const QSharedPointer<Host>& host : hosts)
        {
            if (host && host->GetUUID() == uuid)
                return host;
        }

        return QSharedPointer<Host>();
    }

    bool noRecommendationError(const QHash<QString, QStringList>& recommendations, QStringList& error)
    {
        for (auto it = recommendations.constBegin(); it != recommendations.constEnd(); ++it)
        {
            const QStringList rec = it.value();
            if (!rec.isEmpty() && rec.first().trimmed().compare("wlb", Qt::CaseInsensitive) != 0)
            {
                error = rec;
                return false;
            }
        }

        return true;
    }
}

EvacuateHostAction::EvacuateHostAction(QSharedPointer<Host> host,
                                       QSharedPointer<Host> newCoordinator,
                                       const AcceptNtolChanges& acceptNtolChanges,
                                       const AcceptNtolChangesOnEnable& acceptNtolChangesOnEnable,
                                       QObject* parent)
    : HostAbstractAction(host, "Evacuating host", QString("Evacuating '%1'").arg(host ? host->GetName() : ""), acceptNtolChanges, acceptNtolChangesOnEnable, parent),
      m_newCoordinator(newCoordinator)
{
    this->AddApiMethodToRoleCheck("host.disable");
    this->AddApiMethodToRoleCheck("host.evacuate");
    this->AddApiMethodToRoleCheck("host.remove_from_other_config");
    this->AddApiMethodToRoleCheck("host.add_to_other_config");
    this->AddApiMethodToRoleCheck("host.enable");
    this->AddApiMethodToRoleCheck("pool.designate_new_master");
    this->AddApiMethodToRoleCheck("pool.ha_compute_hypothetical_max_host_failures_to_tolerate");
    this->AddApiMethodToRoleCheck("pool.set_ha_host_failures_to_tolerate");
}

void EvacuateHostAction::run()
{
    const bool coordinator = this->m_host->IsMaster();

    // Before anything is changed on the server, so that there is nothing to undo if the user says no
    this->maybeReduceNtolBeforeOp();

    try
    {
        this->SetDescription(QString("Evacuating '%1'").arg(this->m_host->GetName()));

        // Disable host (0-20%)
        this->disable(0, 20);

        bool tryAgain = false;
        const QSharedPointer<Pool> pool = this->m_host->GetPoolOfOne();

        if (isWlbEnabled(pool))
        {
            QHash<QString, QStringList> hostRecommendations =
                XenAPI::Host::retrieve_wlb_evacuate_recommendations(this->GetSession(), this->m_host->OpaqueRef());

            if (!hostRecommendations.isEmpty())
            {
                QStringList error;
                if (!noRecommendationError(hostRecommendations, error))
                {
                    throw Failure(error.join(": "));
                }

                struct RecItem
                {
                    QString vmRef;
                    QStringList rec;
                };

                QList<RecItem> hostPowerOnRecs;
                QList<RecItem> vmMoveRecs;

                for (auto it = hostRecommendations.constBegin(); it != hostRecommendations.constEnd(); ++it)
                {
                    const QString vmRef = it.key();
                    const QStringList rec = it.value();
                    if (rec.size() <= kRecToHost)
                        continue;

                    QSharedPointer<VM> vm = this->GetConnection()->GetCache()->ResolveObject<VM>(XenObjectType::VM, vmRef);
                    if (!vm)
                        continue;

                    const QString toHostUuid = rec[kRecToHost];
                    QSharedPointer<Host> toHost = findHostByUuid(this->GetConnection(), toHostUuid);
                    if (!toHost)
                        continue;

                    if (vm->IsControlDomain() && !toHost->IsLive())
                        hostPowerOnRecs.append({vmRef, rec});
                    else
                        vmMoveRecs.append({vmRef, rec});
                }

                const int total = hostPowerOnRecs.size() + vmMoveRecs.size();
                if (total > 0)
                {
                    int start = 20;
                    int each = (coordinator ? 80 : 90) / total;

                    for (const RecItem& rec : hostPowerOnRecs)
                    {
                        const QString toHostUuid = rec.rec.value(kRecToHost);
                        QSharedPointer<Host> toHost = findHostByUuid(this->GetConnection(), toHostUuid);
                        if (!toHost)
                            continue;

                        if (!toHost->IsLive())
                        {
                            HostPowerOnAction powerOnAction(toHost, nullptr);
                            powerOnAction.RunSync(this->GetSession());
                        }

                        if (!toHost->IsEnabled())
                        {
                            QString enableTaskRef = XenAPI::Host::async_enable(this->GetSession(), toHost->OpaqueRef());
                            this->pollToCompletion(enableTaskRef, start, start);
                        }
                    }

                    for (const RecItem& rec : vmMoveRecs)
                    {
                        const QString vmRef = rec.vmRef;
                        const QString toHostUuid = rec.rec.value(kRecToHost);
                        QSharedPointer<Host> toHost = findHostByUuid(this->GetConnection(), toHostUuid);
                        if (!toHost)
                            continue;

                        int retry = 3;
                        while (retry > 0)
                        {
                            try
                            {
                                QVariantMap options;
                                options["live"] = "true";
                                QString taskRef = XenAPI::VM::async_pool_migrate(this->GetSession(), vmRef,
                                                                                 toHost->OpaqueRef(), options);
                                this->pollToCompletion(taskRef, start, start + each);
                                start += each;
                                break;
                            } catch (const CancelledException&)
                            {
                                throw;
                            } catch (...)
                            {
                                QThread::sleep(10);
                                retry--;
                            }
                        }
                    }
                }
                else
                {
                    tryAgain = true;
                }
            }
            else
            {
                tryAgain = true;
            }
        }

        if (!isWlbEnabled(pool) || tryAgain)
        {
            QString taskRef = XenAPI::Host::async_evacuate(this->GetSession(), this->m_host->OpaqueRef());
            this->pollToCompletion(taskRef, 20, coordinator ? 80 : 90);
        }

        this->SetDescription(QString("Evacuated '%1'").arg(this->m_host->GetName()));

        // If this is the coordinator and we have a new coordinator, transition
        if (coordinator && this->m_newCoordinator)
        {
            this->SetDescription(QString("Transitioning to new coordinator '%1'")
                               .arg(this->m_newCoordinator->GetName()));

            // Signal to connection that coordinator is changing
            this->GetConnection()->SetCoordinatorMayChange(true);

            try
            {
                QString taskRef = XenAPI::Pool::async_designate_new_master(this->GetSession(), this->m_newCoordinator->OpaqueRef());
                // The coordinator restarts after this, which may cut the connection before it is seen to be finished
                this->setTaskEndsConnection(true);
                this->pollToCompletion(taskRef, 80, 90);
            } catch (...)
            {
                // If designate new master fails, clear the flag
                this->GetConnection()->SetCoordinatorMayChange(false);
                throw;
            }

            this->SetDescription(QString("Transitioned to new coordinator '%1'").arg(this->m_newCoordinator->GetName()));
        }

        this->SetPercentComplete(100);

    } catch (const std::exception& e)
    {
        qWarning() << "EvacuateHostAction: Failed to put the server into maintenance mode, enabling it again:" << e.what();
        try
        {
            this->enableHost(coordinator ? 80 : 90, 100, false);
        } catch (const std::exception& e2)
        {
            qWarning() << "EvacuateHostAction: Failed to enable the server:" << e2.what();
        }
        throw;
    }
}

void EvacuateHostAction::disable(int start, int finish)
{
    this->pollToCompletion(XenAPI::Host::async_disable(this->GetSession(), this->m_host->OpaqueRef()), start, finish);

    XenAPI::Host::remove_from_other_config(this->GetSession(), this->m_host->OpaqueRef(), Host::MAINTENANCE_MODE);
    XenAPI::Host::add_to_other_config(this->GetSession(), this->m_host->OpaqueRef(), Host::MAINTENANCE_MODE, "true");
}
