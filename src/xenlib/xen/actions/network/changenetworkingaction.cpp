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

#include "changenetworkingaction.h"
#include "networkingactionhelpers.h"
#include "../../network/connection.h"
#include "../../session.h"
#include "../../xenapi/xenapi_PIF.h"
#include "../../xenapi/xenapi_PBD.h"
#include "../../xenapi/xenapi_Cluster_host.h"
#include "../../host.h"
#include "../../pif.h"
#include "../../pbd.h"
#include "../../sr.h"
#include "../../clusterhost.h"
#include "../../pool.h"
#include "../../../xencache.h"
#include "../../../utils/misc.h"
#include <QDebug>
#include <algorithm>

ChangeNetworkingAction::ChangeNetworkingAction(XenConnection* connection,
                                               const QSharedPointer<Pool>& pool,
                                               const QSharedPointer<Host>& host,
                                               const QList<PifConfiguration>& configurations,
                                               const QStringList& pifRefsToDisable,
                                               const QString& newManagementPifRef,
                                               const QString& oldManagementPifRef,
                                               bool managementIpChanged,
                                               QObject* parent)
    : AsyncOperation(connection,
                     "Changing Network Configuration",
                     "Reconfiguring host networking",
                     parent),
      m_pool(pool),
      m_host(host),
      m_configurations(configurations),
      m_pifRefsToDisable(pifRefsToDisable),
      m_newManagementPifRef(newManagementPifRef),
      m_oldManagementPifRef(oldManagementPifRef),
      m_managementIpChanged(managementIpChanged)
{
    if (this->m_pool)
    {
        this->m_hosts = this->m_pool->GetHosts();
        if (this->m_hosts.isEmpty() && connection && connection->GetCache())
            this->m_hosts = connection->GetCache()->GetAll<Host>();
        this->m_hosts.erase(std::remove_if(this->m_hosts.begin(), this->m_hosts.end(),
                                     [](const QSharedPointer<Host>& h) { return !h || !h->IsValid(); }),
                      this->m_hosts.end());
        // The order in which the addresses of a range are given out (C# Host.CompareTo). The coordinator has to be the first
        // one, because the dialog shows its address as the start of the range.
        const QString coordinatorRef = this->m_pool->GetMasterHostRef();
        std::sort(this->m_hosts.begin(), this->m_hosts.end(),
                  [&coordinatorRef](const QSharedPointer<Host>& a, const QSharedPointer<Host>& b)
                  {
                      const bool aIsCoordinator = a->OpaqueRef() == coordinatorRef;
                      const bool bIsCoordinator = b->OpaqueRef() == coordinatorRef;
                      if (aIsCoordinator != bIsCoordinator)
                          return aIsCoordinator;
                      const int order = Misc::NaturalCompare(a->GetName(), b->GetName());
                      return order != 0 ? order < 0 : a->OpaqueRef() < b->OpaqueRef();
                  });
    }

    // RBAC dependencies (matches C# ChangeNetworkingAction)
    this->AddApiMethodToRoleCheck("vm.set_memory_limits");
    this->AddApiMethodToRoleCheck("host.management_reconfigure");
    this->AddApiMethodToRoleCheck("pif.reconfigure_ip");
    this->AddApiMethodToRoleCheck("pif.plug");

    if (this->m_pool && this->m_pool->IsValid())
        this->AddApiMethodToRoleCheck("pool.management_reconfigure");

    this->AddApiMethodToRoleCheck("pbd.unplug");
    this->AddApiMethodToRoleCheck("cluster_host.disable");
    this->AddApiMethodToRoleCheck("pif.set_disallow_unplug");
    this->AddApiMethodToRoleCheck("cluster_host.enable");
    this->AddApiMethodToRoleCheck("pbd.plug");
}

void ChangeNetworkingAction::run()
{
    try
    {
        this->GetConnection()->SetExpectDisruption(!this->m_managementIpChanged);
        // The server doesn't answer at the old address any more
        this->setTaskEndsConnection(this->m_managementIpChanged);

        int totalOps = this->m_configurations.count() + this->m_pifRefsToDisable.count();
        if (!this->m_newManagementPifRef.isEmpty())
        {
            totalOps += 1; // Management reconfiguration
        }

        // Determine if we're operating on a pool or single host
        const bool isPool = this->m_pool && this->m_pool->IsValid();

        bool restrictManagementOnVlan = false;
        if (isPool)
        {
            for (const QSharedPointer<Host>& host : this->m_hosts)
            {
                if (host && host->RestrictManagementOnVLAN())
                {
                    restrictManagementOnVlan = true;
                    break;
                }
            }
        }
        else if (this->m_host && this->m_host->RestrictManagementOnVLAN())
        {
            restrictManagementOnVlan = true;
        }

        int inc = totalOps > 0 ? (isPool ? 50 : 100) / totalOps : 100;
        int progress = 0;

        // An interface that stops being the management interface but gets new settings has to wait until management has
        // moved, changing it earlier would cut the connection to the server before that
        const bool movesManagement = !this->m_newManagementPifRef.isEmpty() && !this->m_oldManagementPifRef.isEmpty();
        QList<PifConfiguration> configurations = this->m_configurations;
        QList<PifConfiguration> oldManagementConfigurations;
        if (movesManagement)
        {
            for (int i = configurations.size() - 1; i >= 0; --i)
            {
                if (configurations.at(i).pifRef == this->m_oldManagementPifRef)
                    oldManagementConfigurations.append(configurations.takeAt(i));
            }
        }

        // Bring up / reconfigure on supporters first, then on the coordinator (or single host)
        auto bringUpAll = [this, isPool, inc, &progress](const QList<PifConfiguration>& list)
        {
            if (isPool)
            {
                for (const PifConfiguration& configuration : list)
                {
                    progress += inc;
                    this->bringUpOnHosts(configuration, false, progress);
                }
            }

            for (const PifConfiguration& configuration : list)
            {
                progress += inc;
                this->bringUpOnHosts(configuration, true, progress);
            }
        };

        // Phase 1: Bring up/reconfigure new PIFs
        bringUpAll(configurations);

        // Phase 2: Reconfigure management interface if requested
        if (movesManagement)
        {
            const bool clearDownManagementIP = oldManagementConfigurations.isEmpty();
            progress += inc;

            if (isPool && !restrictManagementOnVlan)
            {
                // Moves it on all hosts. If the server refuses that or the user cancels it, it must not be done host by host.
                NetworkingActionHelpers::poolReconfigureManagement(
                    this, this->m_pool->OpaqueRef(), this->m_newManagementPifRef, this->m_oldManagementPifRef, progress, clearDownManagementIP);
            } else
            {
                if (isPool)
                {
                    NetworkingActionHelpers::reconfigureManagement(
                        this, this->m_oldManagementPifRef, this->m_newManagementPifRef,
                        false, true, progress, clearDownManagementIP); // Supporters
                    progress += inc;
                }

                NetworkingActionHelpers::reconfigureManagement(
                    this, this->m_oldManagementPifRef, this->m_newManagementPifRef,
                    true, true, progress, clearDownManagementIP); // Coordinator or single host
            }

            bringUpAll(oldManagementConfigurations);
        }

        // Phase 3: Bring down old PIFs on supporters first, then coordinator
        if (isPool)
        {
            for (const QString& pifRef : this->m_pifRefsToDisable)
            {
                progress += inc;
                this->bringDownOnHosts(pifRef, false, progress); // Supporters
            }
        }

        for (const QString& pifRef : this->m_pifRefsToDisable)
        {
            progress += inc;
            this->bringDownOnHosts(pifRef, true, progress); // Coordinator (or single host)
        }

        this->SetDescription("Network configuration complete");
        this->GetConnection()->SetExpectDisruption(false);

    } catch (const std::exception& e)
    {
        this->GetConnection()->SetExpectDisruption(false);
        this->setError(QString("Failed to change networking: %1").arg(e.what()));
    }
}

void ChangeNetworkingAction::bringUpOnHosts(const PifConfiguration& configuration, bool thisHost, int hi)
{
    NetworkingActionHelpers::forSomeHosts(this, configuration.pifRef, thisHost, true, hi,
                                          [this, configuration](AsyncOperation*, const QString& existingPifRef, int h) {
                                              if (configuration.keepAddress)
                                              {
                                                  this->changeDns(configuration.dns, existingPifRef, h);
                                                  return;
                                              }
                                              QList<QSharedPointer<PBD>> gfs2Pbds;
                                              this->disableClustering(existingPifRef, gfs2Pbds);
                                              this->bringUp(configuration, existingPifRef, h);
                                              this->enableClustering(existingPifRef, gfs2Pbds);
                                          });
}

void ChangeNetworkingAction::bringDownOnHosts(const QString& pifRef, bool thisHost, int hi)
{
    // Depurpose and clear IP
    NetworkingActionHelpers::forSomeHosts(this, pifRef, thisHost, true, hi,
                                          [this](AsyncOperation* action, const QString& existingPifRef, int h) {
                                              QList<QSharedPointer<PBD>> gfs2Pbds;
                                              this->disableClustering(existingPifRef, gfs2Pbds);
                                              NetworkingActionHelpers::bringDown(action, existingPifRef, h);
                                              this->enableClustering(existingPifRef, gfs2Pbds);
                                          });
}

void ChangeNetworkingAction::changeDns(const QString& dns, const QString& existingPifRef, int hi)
{
    // There is no call for the DNS servers alone, so what this server has now is sent along
    QSharedPointer<PIF> pif = this->GetConnection()->GetCache()->ResolveObject<PIF>(existingPifRef);
    if (pif && pif->IpConfigurationMode().compare("Static", Qt::CaseInsensitive) == 0) // DHCP brings its own DNS servers
    {
        PifConfiguration configuration = PifConfiguration::FromRecord(existingPifRef, pif->GetData());
        configuration.dns = dns;
        NetworkingActionHelpers::reconfigureIP(this, configuration, existingPifRef, hi);
    }
    this->SetPercentComplete(hi);
}

void ChangeNetworkingAction::bringUp(PifConfiguration configuration, const QString& existingPifRef, int hi)
{
    // For static IP in pool environments, calculate IP from range
    if (this->m_pool && configuration.mode.compare("Static", Qt::CaseInsensitive) == 0)
        configuration.ip = this->getIPInRange(configuration.ip, existingPifRef);

    NetworkingActionHelpers::bringUp(this, configuration, existingPifRef, hi);
}

QString ChangeNetworkingAction::getIPInRange(const QString& rangeStart, const QString& existingPifRef) const
{
    if (this->m_hosts.isEmpty())
        return rangeStart;

    QSharedPointer<PIF> existingPif = this->GetConnection()->GetCache()->ResolveObject<PIF>(existingPifRef);
    QString hostRef = existingPif ? existingPif->GetHostRef() : QString();
    if (hostRef.isEmpty())
        throw std::runtime_error("PIF host reference not found");

    int index = -1;
    for (int i = 0; i < this->m_hosts.size(); ++i)
    {
        if (this->m_hosts[i] && this->m_hosts[i]->OpaqueRef() == hostRef)
        {
            index = i;
            break;
        }
    }
    if (index < 0)
        throw std::runtime_error("Host not found for IP range allocation");

    const QStringList bits = rangeStart.split('.');
    if (bits.size() != 4)
        throw std::runtime_error("Invalid IP address format for range allocation");

    bool ok = false;
    int last = bits[3].toInt(&ok);
    if (!ok)
        throw std::runtime_error("Invalid IP address format for range allocation");

    return QString("%1.%2.%3.%4").arg(bits[0], bits[1], bits[2]).arg(last + index);
}

void ChangeNetworkingAction::disableClustering(const QString& pifRef, QList<QSharedPointer<PBD>>& gfs2Pbds)
{
    QSharedPointer<PIF> pif = this->GetConnection()->GetCache()->ResolveObject<PIF>(pifRef);
    if (!pif || !pif->IsValid())
        return;

    if (!pif->IsUsedByClustering())
        return;

    QSharedPointer<Host> host = pif->GetHost();
    if (!host || !host->IsValid())
        return;

    QSharedPointer<ClusterHost> clusterHost;
    const QList<QSharedPointer<ClusterHost>> clusterHosts = this->GetConnection()->GetCache()->GetAll<ClusterHost>();
    for (const QSharedPointer<ClusterHost>& ch : clusterHosts)
    {
        if (ch && ch->IsValid() && ch->GetHostRef() == host->OpaqueRef())
        {
            clusterHost = ch;
            break;
        }
    }
    if (!clusterHost)
        return;

    for (const QSharedPointer<PBD>& pbd : host->GetPBDs())
    {
        if (!pbd || !pbd->IsValid() || !pbd->IsCurrentlyAttached())
            continue;

        QSharedPointer<SR> sr = pbd->GetSR();
        if (!sr || !sr->IsValid())
            continue;

        if (sr->GetType() == "gfs2")
        {
            gfs2Pbds.append(pbd);
            this->SetDescription(QString("Detaching %1 on %2").arg(sr->GetName(), host->GetName()));
            XenAPI::PBD::unplug(this->GetSession(), pbd->OpaqueRef());
        }
    }

    this->SetDescription(QString("Disabling clustering on %1").arg(host->GetName()));
    XenAPI::Cluster_host::disable(this->GetSession(), clusterHost->OpaqueRef());
}

void ChangeNetworkingAction::enableClustering(const QString& pifRef, const QList<QSharedPointer<PBD>>& gfs2Pbds)
{
    QSharedPointer<PIF> pif = this->GetConnection()->GetCache()->ResolveObject<PIF>(pifRef);
    if (!pif || !pif->IsValid())
        return;

    if (!pif->IsUsedByClustering())
        return;

    QSharedPointer<Host> host = pif->GetHost();
    if (!host || !host->IsValid())
        return;

    QSharedPointer<ClusterHost> clusterHost;
    const QList<QSharedPointer<ClusterHost>> clusterHosts = this->GetConnection()->GetCache()->GetAll<ClusterHost>();
    for (const QSharedPointer<ClusterHost>& ch : clusterHosts)
    {
        if (ch && ch->IsValid() && ch->GetHostRef() == host->OpaqueRef())
        {
            clusterHost = ch;
            break;
        }
    }
    if (!clusterHost)
        return;

    this->SetDescription(QString("Enabling clustering on %1").arg(host->GetName()));
    XenAPI::PIF::set_disallow_unplug(this->GetSession(), pif->OpaqueRef(), true);
    XenAPI::Cluster_host::enable(this->GetSession(), clusterHost->OpaqueRef());

    for (const QSharedPointer<PBD>& pbd : gfs2Pbds)
    {
        if (!pbd || !pbd->IsValid() || pbd->IsCurrentlyAttached())
            continue;

        QSharedPointer<SR> sr = pbd->GetSR();
        if (sr && sr->IsValid())
            this->SetDescription(QString("Attaching %1 on %2").arg(sr->GetName(), host->GetName()));
        XenAPI::PBD::plug(this->GetSession(), pbd->OpaqueRef());
    }
}
