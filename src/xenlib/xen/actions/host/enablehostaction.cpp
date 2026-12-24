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

#include "enablehostaction.h"
#include "xenlib/xen/network/connection.h"
#include "xenlib/xen/session.h"
#include "xenlib/xen/pool.h"
#include "xenlib/xen/vm.h"
#include "xenlib/xen/xenapi/xenapi_Host.h"
#include "xenlib/xen/xenapi/xenapi_Pool.h"
#include "xenlib/xen/xenapi/xenapi_VM.h"
#include "xenlib/xencache.h"
#include <QDebug>

EnableHostAction::EnableHostAction(QSharedPointer<Host> host, bool resumeVMs, const AcceptNtolChangesOnEnable& acceptNtolChangesOnEnable, QObject* parent)
    : HostAbstractAction(host, "Enabling host", QString("Exiting maintenance mode for '%1'").arg(host ? host->GetName() : ""), nullptr, acceptNtolChangesOnEnable, parent),
      m_resumeVMs(resumeVMs)
{
    this->AddApiMethodToRoleCheck("host.remove_from_other_config");
    this->AddApiMethodToRoleCheck("host.enable");
    this->AddApiMethodToRoleCheck("vm.pool_migrate");
    this->AddApiMethodToRoleCheck("vm.start_on");
    this->AddApiMethodToRoleCheck("vm.resume_on");
    this->AddApiMethodToRoleCheck("pool.ha_compute_hypothetical_max_host_failures_to_tolerate");
    this->AddApiMethodToRoleCheck("pool.set_ha_host_failures_to_tolerate");
}

void EnableHostAction::run()
{
    this->SetDescription(QString("Exiting maintenance mode for '%1'").arg(this->m_host->GetName()));

    this->enableHost(0, this->m_resumeVMs ? 10 : 100, true);

    if (this->m_resumeVMs)
    {
        // Bring back what EvacuateHostDialog wrote down
        XenAPI::Session* session = this->GetSession();
        const QString hostRef = this->m_host->OpaqueRef();
        const QList<QSharedPointer<VM>> migrated = this->m_host->GetMigratedEvacuatedVMs();
        const QList<QSharedPointer<VM>> halted = this->m_host->GetHaltedEvacuatedVMs();
        const QList<QSharedPointer<VM>> suspended = this->m_host->GetSuspendedEvacuatedVMs();
        this->m_host->ClearEvacuatedVMs(session);

        const int count = migrated.size() + halted.size() + suspended.size();
        const int each = count > 0 ? 90 / count : 0;
        int start = 10;
        const auto poll = [this, each, &start](const QString& taskRef)
        {
            this->pollToCompletion(taskRef, start, start + each);
            start += each;
        };
        for (const QSharedPointer<VM>& vm : migrated)
        {
            // The ones that never left are where they belong
            if (vm->GetResidentOnRef() != hostRef)
                poll(XenAPI::VM::async_pool_migrate(session, vm->OpaqueRef(), hostRef, QVariantMap{{"live", "true"}}));
        }
        for (const QSharedPointer<VM>& vm : halted)
            poll(XenAPI::VM::async_start_on(session, vm->OpaqueRef(), hostRef, false, false));
        for (const QSharedPointer<VM>& vm : suspended)
            poll(XenAPI::VM::async_resume_on(session, vm->OpaqueRef(), hostRef, false, false));
    }

    this->SetDescription(QString("Exited maintenance mode for '%1'").arg(this->m_host->GetName()));
}
