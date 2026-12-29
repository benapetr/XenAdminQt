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

#include "srrepairaction.h"
#include "../../network/connection.h"
#include "../../../xencache.h"
#include "../../cluster.h"
#include "../../pool.h"
#include "../../session.h"
#include "../../sr.h"
#include "../../xenapi/xenapi_Cluster.h"
#include "../../xenapi/xenapi_SR.h"
#include "../../xenapi/xenapi_PBD.h"
#include "../../xenapi/xenapi_Host.h"
#include <QDebug>

SrRepairAction::SrRepairAction(QSharedPointer<SR> sr,
                               bool isSharedAction,
                               QObject* parent)
    : AsyncOperation(sr ? sr->GetConnection() : nullptr,
                     isSharedAction ? QString("Sharing SR '%1'").arg(sr ? sr->GetName() : "")
                                    : QString("Repairing SR '%1'").arg(sr ? sr->GetName() : ""),
                     isSharedAction ? QString("Sharing storage repository...")
                                    : QString("Repairing storage repository..."),
                     parent),
      m_sr(sr), m_isSharedAction(isSharedAction)
{
    if (sr)
    {
        this->setAppliesToFromObject(sr);
    }

    // RBAC dependencies
    this->AddApiMethodToRoleCheck("PBD.plug");
    this->AddApiMethodToRoleCheck("PBD.create");
}

void SrRepairAction::run()
{
    if (!this->m_sr)
    {
        this->setError("No SR specified for repair");
        return;
    }

    XenAPI::Session* session = this->GetSession();
    if (!session || !session->IsLoggedIn())
    {
        this->setError("Not connected to XenServer");
        return;
    }

    qDebug() << "SrRepairAction: Repairing SR" << this->m_sr->GetName();

    QString srRef = this->m_sr->OpaqueRef();
    bool srShared = this->m_sr->IsShared();

    // Get all PBDs for this SR
    QVariant pbdsVar = XenAPI::SR::get_PBDs(session, srRef);
    QStringList pbdRefs;

    if (pbdsVar.canConvert<QStringList>())
    {
        pbdRefs = pbdsVar.toStringList();
    } else if (pbdsVar.canConvert<QVariantList>())
    {
        for (const QVariant& pbd : pbdsVar.toList())
        {
            pbdRefs.append(pbd.toString());
        }
    }

    // Get template PBD for creating new ones (use first PBD)
    QString templatePbdRef;
    QVariantMap templateDeviceConfig;

    if (!pbdRefs.isEmpty())
    {
        templatePbdRef = pbdRefs.first();
        try
        {
            QVariantMap pbdRecord = XenAPI::PBD::get_record(session, templatePbdRef);
            templateDeviceConfig = pbdRecord.value("device_config").toMap();
        } catch (const std::exception& e)
        {
            qWarning() << "SrRepairAction: Failed to get template PBD:" << e.what();
        }
    }

    // Get all hosts
    QVariant hostsVar;
    try
    {
        hostsVar = XenAPI::Host::get_all(session);
    } catch (const std::exception& e)
    {
        this->setError(QString("Failed to get host list: %1").arg(e.what()));
        return;
    }

    QStringList hostRefs;
    if (hostsVar.canConvert<QStringList>())
    {
        hostRefs = hostsVar.toStringList();
    } else if (hostsVar.canConvert<QVariantList>())
    {
        for (const QVariant& host : hostsVar.toList())
        {
            hostRefs.append(host.toString());
        }
    }

    if (hostRefs.isEmpty())
    {
        this->setError("No hosts found in pool");
        return;
    }

    XenConnection* connection = this->m_sr->GetConnection();
    XenCache* cache = connection ? connection->GetCache() : nullptr;
    QSharedPointer<Pool> pool = cache ? cache->GetPoolOfOne() : QSharedPointer<Pool>();
    const QString coordinatorRef = pool ? pool->GetMasterHostRef() : QString();
    if (!coordinatorRef.isEmpty() && hostRefs.removeAll(coordinatorRef) > 0)
        hostRefs.prepend(coordinatorRef);

    // A server that is missing from the cluster can't attach a GFS2 SR
    const QList<QSharedPointer<Cluster>> clusters = cache && this->m_sr->GetType() == "gfs2"
        ? cache->GetAll<Cluster>(XenObjectType::Cluster) : QList<QSharedPointer<Cluster>>();
    if (!clusters.isEmpty())
    {
        try
        {
            XenAPI::Cluster::pool_resync(session, clusters.first()->OpaqueRef());
        } catch (const std::exception& e)
        {
            qWarning() << "SrRepairAction: Failed to resync the cluster:" << e.what();
        }
    }

    int max = hostRefs.count() * 2; // 2 operations per host: create PBD + plug
    int current = 0;

    QString lastError;
    QString lastErrorDescription;

    for (const QString& hostRef : hostRefs)
    {
        this->checkCancelled(); // The server may not be able to cancel what it has begun

        // Check if this host already has a PBD to this SR
        bool hasPbd = false;
        QString existingPbdRef;
        bool pbdAttached = false;

        for (const QString& pbdRef : pbdRefs)
        {
            try
            {
                QVariantMap pbdRecord = XenAPI::PBD::get_record(session, pbdRef);
                if (pbdRecord.value("host").toString() == hostRef)
                {
                    hasPbd = true;
                    existingPbdRef = pbdRef;
                    pbdAttached = pbdRecord.value("currently_attached").toBool();
                    break;
                }
            } catch (const std::exception& e)
            {
                qWarning() << "SrRepairAction: Failed to get PBD record:" << e.what();
            }
        }

        // Create PBD if it doesn't exist and SR is shared
        if (!hasPbd && srShared && !templateDeviceConfig.isEmpty())
        {
            qDebug() << "SrRepairAction: Creating PBD for host" << hostRef;
            this->SetDescription("Creating storage connection for host...");

            QVariantMap newPbdRecord;
            newPbdRecord["SR"] = srRef;
            newPbdRecord["host"] = hostRef;
            newPbdRecord["device_config"] = templateDeviceConfig;
            newPbdRecord["currently_attached"] = false;

            try
            {
                QString taskRef = XenAPI::PBD::async_create(session, newPbdRecord);
                int progressStart = (current * 100) / max;
                int progressEnd = ((current + 1) * 100) / max;
                this->pollToCompletion(taskRef, progressStart, progressEnd);

                existingPbdRef = this->GetResult();
                hasPbd = true;
                pbdAttached = false;

                current++;
            } catch (const CancelledException&)
            {
                throw;
            } catch (const std::exception& e)
            {
                lastError = QString("Failed to create PBD: %1").arg(e.what());
                lastErrorDescription = GetDescription();
                qWarning() << "SrRepairAction:" << lastError;
                current++;
                continue; // Continue with other hosts
            }
        } else
        {
            current++;
        }

        // Plug PBD if it exists but not attached
        if (hasPbd && !pbdAttached && !existingPbdRef.isEmpty())
        {
            this->checkCancelled();
            qDebug() << "SrRepairAction: Plugging PBD" << existingPbdRef;
            this->SetDescription("Plugging storage on host...");

            try
            {
                QString taskRef = XenAPI::PBD::async_plug(session, existingPbdRef);
                int progressStart = (current * 100) / max;
                int progressEnd = ((current + 1) * 100) / max;
                this->pollToCompletion(taskRef, progressStart, progressEnd);

                current++;
            } catch (const CancelledException&)
            {
                throw;
            } catch (const std::exception& e)
            {
                lastError = QString("Failed to plug PBD: %1").arg(e.what());
                lastErrorDescription = GetDescription();
                qWarning() << "SrRepairAction:" << lastError;
                current++;
                continue; // Continue with other hosts
            }
        } else
        {
            current++;
        }
    }

    // Report last error if any occurred
    if (!lastError.isEmpty())
    {
        this->SetDescription(lastErrorDescription);
        throw std::runtime_error(lastError.toStdString());
    }

    // Success
    this->SetPercentComplete(100);
    if (this->m_isSharedAction)
        this->SetDescription(QString("SR '%1' shared successfully").arg(this->m_sr->GetName()));
    else
        this->SetDescription(QString("SR '%1' repaired successfully").arg(this->m_sr->GetName()));

    qDebug() << "SrRepairAction: Repair complete";
}
