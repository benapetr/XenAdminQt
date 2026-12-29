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

#include "shutdownhostaction.h"
#include "../../network/connection.h"
#include "../../session.h"
#include "../../pool.h"
#include "../../vm.h"
#include "../../../xencache.h"
#include "../../xenapi/xenapi_Host.h"
#include "../../xenapi/xenapi_Pool.h"
#include "../../xenapi/xenapi_VM.h"
#include "../../xenapi/xenapi_Task.h"
#include <QDebug>

ShutdownHostAction::ShutdownHostAction(QSharedPointer<Host> host,
                                       const AcceptNtolChanges& acceptNtolChanges,
                                       QObject* parent)
    : HostAbstractAction(host, QString("Shutting down %1").arg(host->GetName()), "Waiting...", acceptNtolChanges, nullptr, parent)
{
    this->AddApiMethodToRoleCheck("host.disable");
    this->AddApiMethodToRoleCheck("host.enable");
    this->AddApiMethodToRoleCheck("host.shutdown");
    this->AddApiMethodToRoleCheck("vm.clean_shutdown");
    this->AddApiMethodToRoleCheck("vm.hard_shutdown");
    this->AddApiMethodToRoleCheck("pool.ha_compute_hypothetical_max_host_failures_to_tolerate");
    this->AddApiMethodToRoleCheck("pool.set_ha_host_failures_to_tolerate");
    this->AddApiMethodToRoleCheck("task.add_to_other_config");
}

void ShutdownHostAction::run()
{
    const bool wasEnabled = this->m_host->IsEnabled();
    try
    {
        this->SetDescription(QString("Shutting down %1...").arg(this->m_host->GetName()));

        // Step 1: Maybe reduce ntol before operation (HA support)
        this->maybeReduceNtolBeforeOp();

        // Step 2: Shutdown all VMs on the host
        this->shutdownVMs(false); // false = for shutdown (not reboot) 

        // Step 3: Shutdown the host
        QString taskRef = XenAPI::Host::async_shutdown(this->GetSession(), this->m_host->OpaqueRef());

        // WLB task metadata (C# adds this when available)
        QSharedPointer<Pool> pool = this->m_host->GetPoolOfOne();
        if (pool && pool->IsWLBEnabled() && !pool->WLBUrl().isEmpty())
        {
            QVariantMap otherConfig = this->m_host->GetOtherConfig();
            const QString wlbRecId = otherConfig.value("wlb_optimizing_pool").toString();
            if (!wlbRecId.isEmpty())
            {
                XenAPI::Task::add_to_other_config(this->GetSession(), taskRef, "wlb_advised", wlbRecId);
                XenAPI::Task::add_to_other_config(this->GetSession(), taskRef, "wlb_action", "host_poweroff");
                XenAPI::Task::add_to_other_config(this->GetSession(), taskRef, "wlb_action_obj_ref", this->m_host->OpaqueRef());
                XenAPI::Task::add_to_other_config(this->GetSession(), taskRef, "wlb_action_obj_type", "host");
            }
        }

        // It may cut the connection before it is seen to be finished
        this->setTaskEndsConnection(this->m_host->IsMaster());
        this->pollToCompletion(taskRef, 95, 100);

        // Step 4: End connection if this is the coordinator
        // Note: This will be handled by connection management in Qt
        // For now, just log it
        qDebug() << "ShutdownHostAction: Host shutdown successfully";

        this->SetDescription(QString("%1 shut down").arg(this->m_host->GetName()));

        if (this->m_host->IsMaster())
        {
            XenConnection* connection = this->GetConnection();
            if (connection)
                connection->EndConnect(true, false);
        }

    } catch (const CancelledException&)
    {
        throw;
    } catch (const std::exception& e)
    {
        qWarning() << "ShutdownHostAction: Failed to shut down the server:" << e.what();
        if (wasEnabled)
            this->tryEnableHost();
        this->setError(QString("Failed to shutdown host: %1").arg(e.what()));
    }
}
