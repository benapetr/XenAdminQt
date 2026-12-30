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

#include "addhosttopoolaction.h"
#include "../../network/connection.h"
#include "../../session.h"
#include "../../xenapi/xenapi_Pool.h"
#include "../../pooljoinrules.h"
#include "../../pool.h"
#include "../../host.h"
#include "../../sr.h"
#include "../../xenobject.h"
#include "../../../xencache.h"
#include <memory>
#include <stdexcept>

AddHostToPoolAction::AddHostToPoolAction(XenConnection* poolConnection, XenConnection* hostConnection, QSharedPointer<Host> joiningHost, bool auto_delete, QObject* parent)
    : AsyncOperation(hostConnection, // Use host connection as primary (matches C# pattern)
                     QString("Adding host to pool"),
                     QString("Join pool operation"),
                     parent),
      m_poolConnection(poolConnection),
      m_hostConnection(hostConnection),
      m_joiningHost(joiningHost)
{
    // Note: We don't use the Host object in this simplified version
    // The C# version uses it for licensing and AD checks
    this->m_autoDelete = auto_delete;

    // RBAC dependencies (matches C# AddHostToPoolAction)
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

void AddHostToPoolAction::run()
{
    try
    {
        this->SetPercentComplete(0);
        this->SetDescription("Preparing to join pool...");

        // The other server has to reach the coordinator, which may not be possible at the address that is used here
        const QSharedPointer<Pool> pool = this->m_poolConnection->GetCache()->GetPoolOfOne();
        const QSharedPointer<Host> coordinator = pool ? pool->GetMasterHost() : QSharedPointer<Host>();
        QString coordinatorAddress = coordinator ? coordinator->GetAddress() : QString();
        if (coordinatorAddress.isEmpty())
            coordinatorAddress = this->m_poolConnection->GetHostname();

        // As in C#, not from the pool's session: that has the password of the login, which may have been changed since
        const QString username = this->m_poolConnection->GetUsername();
        const QString password = this->m_poolConnection->GetPassword();

        if (coordinatorAddress.isEmpty() || username.isEmpty() || password.isEmpty())
        {
            throw std::runtime_error("Missing pool connection credentials");
        }

        // C# FixAd: a server without AD joining a pool that uses it is joined to the domain first
        this->fixAd();

        this->SetPercentComplete(5);
        this->SetDescription("Joining pool...");

        // Call Pool.async_join from the JOINING HOST's GetSession (matches C# pattern where
        // the action's primary connection is the joining host)
        // This is critical - Pool.async_join must be called from the host being joined, not the pool
        QString taskRef = XenAPI::Pool::async_join(this->GetSession(), coordinatorAddress, username, password);

        // Poll to completion using host's session (already our primary session)
        this->pollToCompletion(taskRef, 5, 90);

        this->SetPercentComplete(90);
        this->SetDescription("Join complete");

        // C# then takes a session on the pool (the joining server's own session dies as its
        // database is reset) and clears the pool's default SRs if the default isn't shared
        const std::unique_ptr<XenAPI::Session> session(XenAPI::Session::DuplicateSession(this->m_poolConnection->GetSession(), nullptr));
        if (!session)
            throw std::runtime_error("Could not open a session on the pool");
        ClearNonSharedSrs(this->m_poolConnection, session.get());

        // Not ported from C#: FixLicensing (XCP-ng has no licensing).
        // Removing the joined server's own connection is done by AddHostToPoolCommand once
        // this action is gone (C# OnCompleted: ConnectionsManager.ClearCacheAndRemoveConnection).

        this->SetDescription("Host added to pool successfully");

    } catch (const std::exception& e)
    {
        if (this->IsCancelled())
        {
            SetDescription("Join cancelled");
        } else
        {
            setError(QString("Failed to add host to pool: %1").arg(e.what()));
        }
    }
}

void AddHostToPoolAction::ClearNonSharedSrs(XenConnection* poolConnection, XenAPI::Session* session)
{
    // C# PoolAction.ClearNonSharedSrs: a pool whose default SR is local storage is a
    // configuration the GUI doesn't allow, so clear the default, crash dump and suspend SRs
    const QSharedPointer<Pool> pool = poolConnection->GetCache()->GetPoolOfOne();
    const QSharedPointer<SR> defaultSr = pool ? pool->GetDefaultSR() : QSharedPointer<SR>();
    if (!defaultSr || defaultSr->IsShared())
        return;

    XenAPI::Pool::set_default_SR(session, pool->OpaqueRef(), XENOBJECT_NULL);
    XenAPI::Pool::set_crash_dump_SR(session, pool->OpaqueRef(), XENOBJECT_NULL);
    XenAPI::Pool::set_suspend_image_SR(session, pool->OpaqueRef(), XENOBJECT_NULL);
}

void AddHostToPoolAction::fixAd()
{
    // C# PoolAction.FixAd for the hosts PoolJoinRules.CompatibleAdConfig rejects: the
    // joining server has no AD and the pool does, so the server joins the pool's domain
    XenCache* poolCache = this->m_poolConnection ? this->m_poolConnection->GetCache() : nullptr;
    QSharedPointer<Pool> pool = poolCache ? poolCache->GetPoolOfOne() : QSharedPointer<Pool>();
    QSharedPointer<Host> coordinator = pool ? pool->GetMasterHost() : QSharedPointer<Host>();
    if (!coordinator || !this->m_joiningHost || PoolJoinRules::CompatibleAdConfig(this->m_joiningHost, coordinator, false))
        return;
    if (!this->m_adPrompt)
        return;  // xapi will refuse the join with its AD mismatch error

    this->SetDescription(tr("Enabling Active Directory Authentication"));
    if (!EnableAdAction::EnableForPool(coordinator->ExternalAuthServiceName(), {{this->GetSession(), this->m_hostConnection}}, this->m_adPrompt))
        this->cancelRun();
}
