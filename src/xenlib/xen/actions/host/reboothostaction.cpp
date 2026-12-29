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

#include "reboothostaction.h"
#include "../../network/connection.h"
#include "../../session.h"
#include "../../vm.h"
#include "../../pool.h"
#include "../../../xencache.h"
#include "../../xenapi/xenapi_Host.h"
#include "../../xenapi/xenapi_Pool.h"
#include "../../xenapi/xenapi_VM.h"
#include "../../failure.h"
#include <QDebug>

RebootHostAction::RebootHostAction(QSharedPointer<Host> host,
                                   const AcceptNtolChanges& acceptNtolChanges,
                                   QObject* parent)
    : HostAbstractAction(host, QString("Rebooting %1").arg(host->GetName()), "Waiting...", acceptNtolChanges, nullptr, parent)
{
    this->AddApiMethodToRoleCheck("host.disable");
    this->AddApiMethodToRoleCheck("host.enable");
    this->AddApiMethodToRoleCheck("host.reboot");
    this->AddApiMethodToRoleCheck("vm.clean_shutdown");
    this->AddApiMethodToRoleCheck("vm.hard_shutdown");
    this->AddApiMethodToRoleCheck("pool.ha_compute_hypothetical_max_host_failures_to_tolerate");
    this->AddApiMethodToRoleCheck("pool.set_ha_host_failures_to_tolerate");
}

void RebootHostAction::run()
{
    const bool wasEnabled = this->m_host->IsEnabled();
    try
    {
        this->SetDescription(QString("Rebooting %1...").arg(this->m_host->GetName()));

        // Step 1: Maybe reduce ntol before operation (HA support)
        this->maybeReduceNtolBeforeOp();

        // Step 2: Shutdown all VMs on the host
        this->shutdownVMs(true); // true = for reboot

        // Step 3: Reboot the host
        QString taskRef = XenAPI::Host::async_reboot(this->GetSession(), this->m_host->OpaqueRef());
        // It may cut the connection before it is seen to be finished
        this->setTaskEndsConnection(this->m_host->IsMaster());
        this->pollToCompletion(taskRef, 95, 100);

        // Step 4: Interrupt connection if this is the coordinator
        // Note: This will be handled by connection management in Qt
        // For now, just log it
        qDebug() << "RebootHostAction: Host rebooted successfully";

        this->SetDescription(QString("%1 rebooted").arg(this->m_host->GetName()));

        // Step 4: Interrupt connection if this is the coordinator
        if (this->m_host->IsMaster())
        {
            XenConnection* connection = this->GetConnection();
            if (connection)
                connection->Interrupt(this);
        }
    } catch (const CancelledException&)
    {
        throw;
    } catch (const Failure& failure)
    {
        const QStringList description = failure.errorDescription();
        qWarning() << "RebootHostAction: Failure rebooting host:" << description;

        // Try to re-enable the host on error
        if (wasEnabled)
            this->tryEnableHost();

        if (description.size() > 1 && description[0] == Failure::VM_FAILED_SHUTDOWN_ACKNOWLEDGMENT)
        {
            const QString vmRef = description[1];
            QString vmName = vmRef;
            XenConnection* connection = this->GetConnection();
            if (connection && connection->GetCache())
            {
                QSharedPointer<VM> vm = connection->GetCache()->ResolveObject<VM>(vmRef);
                if (vm)
                    vmName = vm->GetName();
            }

            this->setError(QString("VM '%1' did not acknowledge the need to shut down. "
                                   "Please shut down VMs manually and try again.")
                               .arg(vmName));
        }
        else
        {
            this->setError(QString("Failed to reboot host: %1").arg(failure.message()));
        }
    } catch (const std::exception& e)
    {
        QString error = e.what();
        qWarning() << "RebootHostAction: Exception rebooting host:" << error;

        // Try to re-enable the host on error
        if (wasEnabled)
            this->tryEnableHost();

        this->setError(QString("Failed to reboot host: %1").arg(error));
    }
}
