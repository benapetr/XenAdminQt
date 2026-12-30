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

#include "srreattachaction.h"
#include "../../network/connection.h"
#include "../../session.h"
#include "../../../xencache.h"
#include "../../sr.h"
#include "../../host.h"
#include "../../xenapi/xenapi_SR.h"
#include "../../xenapi/xenapi_PBD.h"
#include "../../xenapi/xenapi_Host.h"
#include <QDebug>

SrReattachAction::SrReattachAction(QSharedPointer<SR> sr,
                                   const QString& name,
                                   const QString& description,
                                   const QVariantMap& deviceConfig,
                                   QObject* parent)
    : AsyncOperation(sr ? sr->GetConnection() : nullptr,
                     QString("Reattaching SR '%1'").arg(name),
                     QString("Reattaching storage repository..."),
                     parent),
      m_sr(sr), m_name(name), m_description(description), m_deviceConfig(deviceConfig)
{
    if (sr)
    {
        this->setAppliesToFromObject(sr);
    }

    // RBAC dependencies (matches C# SrReattachAction)
    this->AddApiMethodToRoleCheck("SR.set_name_label");
    this->AddApiMethodToRoleCheck("SR.set_name_description");
    this->AddApiMethodToRoleCheck("PBD.create");
    this->AddApiMethodToRoleCheck("PBD.plug");
}

void SrReattachAction::run()
{
    if (!this->m_sr)
    {
        this->setError("No SR specified for reattachment");
        return;
    }

    qDebug() << "SrReattachAction: Reattaching SR" << this->m_sr->GetUUID()
             << "name:" << this->m_name
             << "description:" << this->m_description;

    XenAPI::Session* session = this->GetSession();
    if (!session || !session->IsLoggedIn())
    {
        this->setError("Not connected to XenServer");
        return;
    }

    this->SetDescription("Reattaching storage repository...");

    QString srRef = this->m_sr->OpaqueRef();

    // Get all hosts in the pool using XenAPI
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

    // Create and plug PBDs for each host with new device config
    int progressPerHost = 100 / (hostRefs.count() * 2); // 2 steps per host (create + plug)
    int currentProgress = 0;

    for (const QString& hostRef : hostRefs)
    {
        // Create PBD
        qDebug() << "SrReattachAction: Creating PBD for host" << hostRef;
        this->SetDescription("Creating storage connection for host...");

        QVariantMap pbdRecord;
        pbdRecord["SR"] = srRef;
        pbdRecord["host"] = hostRef;
        pbdRecord["device_config"] = this->m_deviceConfig;
        pbdRecord["currently_attached"] = false;

        QString pbdRef;
        try
        {
            QString taskRef = XenAPI::PBD::async_create(session, pbdRecord);
            this->pollToCompletion(taskRef, currentProgress, currentProgress + progressPerHost);
            pbdRef = this->GetResult();
            currentProgress += progressPerHost;
        } catch (const std::exception& e)
        {
            this->setError(QString("Failed to create PBD for host: %1")
                         .arg(e.what()));
            return;
        }

        // Plug PBD
        qDebug() << "SrReattachAction: Plugging PBD";
        this->SetDescription("Plugging storage on host...");

        try
        {
            QString taskRef = XenAPI::PBD::async_plug(session, pbdRef);
            this->pollToCompletion(taskRef, currentProgress, currentProgress + progressPerHost);
            currentProgress += progressPerHost;
        } catch (const std::exception& e)
        {
            this->setError(QString("Failed to plug PBD: %1")
                         .arg(e.what()));
            return;
        }
    }

    // Update SR name and description
    qDebug() << "SrReattachAction: Updating SR metadata";
    this->SetDescription("Updating storage repository properties...");

    try
    {
        XenAPI::SR::set_name_label(session, srRef, this->m_name);
        XenAPI::SR::set_name_description(session, srRef, this->m_description);
    } catch (const std::exception& e)
    {
        this->setError(QString("The storage repository was attached, but its name and description could not be changed: %1")
                     .arg(e.what()));
        return;
    }

    this->SetDescription("Storage repository attached successfully");
    this->SetPercentComplete(100);
}
