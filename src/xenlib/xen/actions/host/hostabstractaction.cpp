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

#include "hostabstractaction.h"
#include "hahelpers.h"
#include "../../network/connection.h"
#include "../../pool.h"
#include "../../session.h"
#include "../../vm.h"
#include "../../xenapi/xenapi_Host.h"
#include "../../xenapi/xenapi_Pool.h"
#include "../../xenapi/xenapi_VM.h"
#include <QDebug>

HostAbstractAction::HostAbstractAction(QSharedPointer<Host> host, const QString& title, const QString& description,
                                       const AcceptNtolChanges& acceptNtolChanges, const AcceptNtolChangesOnEnable& acceptNtolChangesOnEnable,
                                       QObject* parent)
    : AsyncOperation(host ? host->GetConnection() : nullptr, title, description, parent),
      m_host(host),
      m_acceptNtolChanges(acceptNtolChanges),
      m_acceptNtolChangesOnEnable(acceptNtolChangesOnEnable)
{
    if (!host)
        throw std::invalid_argument("Host cannot be null");
    this->setAppliesToFromObject(host);
}

void HostAbstractAction::maybeReduceNtolBeforeOp()
{
    const QSharedPointer<Pool> pool = this->m_host->GetPoolOfOne();
    if (!pool || !pool->HAEnabled())
        return;

    const qint64 max = XenAPI::Pool::ha_compute_hypothetical_max_host_failures_to_tolerate(this->GetSession(), HostHaHelpers::BuildHaConfiguration(this->GetConnection()));
    const qint64 current = pool->HAHostFailuresToTolerate();
    const qint64 target = qMax<qint64>(0, max - 1);
    if (current <= target)
        return;

    if (this->m_acceptNtolChanges && this->m_acceptNtolChanges(pool, current, target))
        this->cancelRun();

    // At least one failure can be tolerated then, which is the server that is about to be disabled
    XenAPI::Pool::set_ha_host_failures_to_tolerate(this->GetSession(), pool->OpaqueRef(), target);
}

void HostAbstractAction::shutdownVMs(bool isForReboot)
{
    this->pollToCompletion(XenAPI::Host::async_disable(this->GetSession(), this->m_host->OpaqueRef()), 0, 1);
    try
    {
        QList<QSharedPointer<VM>> toShutdown;
        for (const QSharedPointer<VM>& vm : this->m_host->GetResidentVMs())
        {
            if (vm->IsRunning() && !vm->IsControlDomain())
                toShutdown.append(vm);
        }
        if (toShutdown.isEmpty())
            return;

        const int step = 94 / toShutdown.size();
        for (int i = 0; i < toShutdown.size(); ++i)
        {
            const QSharedPointer<VM>& vm = toShutdown.at(i);
            this->SetDescription((isForReboot ? tr("Rebooting: Shutting down VM %1 (%2/%3)") : tr("Shutting down VM %1 (%2/%3)"))
                                     .arg(vm->GetName()).arg(i + 1).arg(toShutdown.size()));
            const QString taskRef = vm->GetAllowedOperations().contains("clean_shutdown")
                ? XenAPI::VM::async_clean_shutdown(this->GetSession(), vm->OpaqueRef())
                : XenAPI::VM::async_hard_shutdown(this->GetSession(), vm->OpaqueRef());
            this->pollToCompletion(taskRef, 1 + i * step, 1 + (i + 1) * step);
        }
    } catch (const std::exception& e)
    {
        qWarning() << "HostAbstractAction: Failed to shut down the VMs:" << e.what();
        // So that the user can shut them down
        this->tryEnableHost();
        throw;
    }
}

void HostAbstractAction::enableHost(int start, int finish, bool queryNtolIncrease)
{
    XenAPI::Host::remove_from_other_config(this->GetSession(), this->m_host->OpaqueRef(), Host::MAINTENANCE_MODE);
    this->pollToCompletion(XenAPI::Host::async_enable(this->GetSession(), this->m_host->OpaqueRef()), start, finish);

    const QSharedPointer<Pool> pool = this->m_host->GetPoolOfOne();
    if (!queryNtolIncrease || !this->m_acceptNtolChangesOnEnable || !pool || !pool->HAEnabled())
        return;

    const qint64 max = XenAPI::Pool::ha_compute_hypothetical_max_host_failures_to_tolerate(this->GetSession(), HostHaHelpers::BuildHaConfiguration(this->GetConnection()));
    const qint64 current = pool->HAHostFailuresToTolerate();
    if (current < max && this->m_acceptNtolChangesOnEnable(pool, this->m_host, current, max))
        XenAPI::Pool::set_ha_host_failures_to_tolerate(this->GetSession(), pool->OpaqueRef(), max);
}

void HostAbstractAction::tryEnableHost()
{
    try
    {
        XenAPI::Host::enable(this->GetSession(), this->m_host->OpaqueRef());
    } catch (const std::exception& e)
    {
        qWarning() << "HostAbstractAction: Failed to enable the server after an error:" << e.what();
    }
}
