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

#include "editmultipathaction.h"
#include "xenlib/xen/host.h"
#include "xenlib/xen/session.h"
#include "xenlib/xen/apiversion.h"
#include "xenlib/xen/network/connection.h"
#include "xenlib/xen/xenapi/xenapi_Host.h"
#include "xenlib/xen/xenapi/xenapi_PBD.h"
#include <QDebug>

const char* EditMultipathAction::DEFAULT_MULTIPATH_HANDLE = "dmp";
const char* EditMultipathAction::MULTIPATH_KEY = "multipathing";
const char* EditMultipathAction::MULTIPATH_HANDLE_KEY = "multipathhandle";

EditMultipathAction::EditMultipathAction(QSharedPointer<Host> host, bool enableMultipath, bool suppressHistory, QObject* parent)
    : AsyncOperation(host->GetConnection(),
                     QString("Changing multipath setting on %1").arg(host->GetName()),
                     QString("Changing multipath..."),
                     suppressHistory,
                     parent),
      m_host(host), m_enableMultipath(enableMultipath)
{
    // Set applies-to context
    if (host)
        this->setAppliesToFromObject(host);

    XenConnection* conn = host ? host->GetConnection() : nullptr;
    XenAPI::Session* session = conn ? conn->GetSession() : nullptr;
    const bool supportsSetMultipathing = session && session->ApiVersionMeets(APIVersion::API_2_10);

    this->AddApiMethodToRoleCheck("PBD.plug");
    this->AddApiMethodToRoleCheck("PBD.unplug");
    if (supportsSetMultipathing)
    {
        this->AddApiMethodToRoleCheck("host.set_multipathing");
    } else
    {
        this->AddApiMethodToRoleCheck("host.add_to_other_config");
        this->AddApiMethodToRoleCheck("host.remove_from_other_config");
    }
    this->AddApiMethodToRoleCheck("host.remove_from_other_config");
    if (this->m_enableMultipath)
        this->AddApiMethodToRoleCheck("host.add_to_other_config");
}

void EditMultipathAction::run()
{
    if (!this->m_host)
    {
        this->setError("No host specified");
        return;
    }

    XenAPI::Session* sess = this->GetSession();
    if (!sess || !sess->IsLoggedIn())
    {
        this->setError("Not connected to XenServer");
        return;
    }

    qDebug() << "EditMultipathAction: Changing multipath setting on host" << this->m_host->GetName()
             << "to" << this->m_enableMultipath;

    QString hostRef = this->m_host->OpaqueRef();
    QStringList pluggedPBDs;

    try
    {
        // Get all PBDs for this host
        QVariantMap hostRecord = this->m_host->GetData();
        QVariantList pbdRefs = hostRecord.value("PBDs").toList();

        // Step 1: Unplug all currently attached PBDs
        this->SetDescription("Unplugging storage connections...");
        foreach (const QVariant& pbdRefVar, pbdRefs)
        {
            QString pbdRef = pbdRefVar.toString();
            
            // Check if currently attached
            bool attached = XenAPI::PBD::get_currently_attached(sess, pbdRef);
            if (attached)
            {
                qDebug() << "EditMultipathAction: Unplugging PBD" << pbdRef;
                XenAPI::PBD::unplug(sess, pbdRef);
                pluggedPBDs.append(pbdRef);
            }
        }

        // Step 2: Set multipath configuration
        this->SetDescription("Configuring multipath setting...");

        const bool supportsSetMultipathing = sess->ApiVersionMeets(APIVersion::API_2_10);
        if (supportsSetMultipathing)
        {
            XenAPI::Host::set_multipathing(sess, hostRef, this->m_enableMultipath);
        } else
        {
            XenAPI::Host::remove_from_other_config(sess, hostRef, MULTIPATH_KEY);
            XenAPI::Host::add_to_other_config(sess, hostRef, MULTIPATH_KEY,
                                              this->m_enableMultipath ? "true" : "false");
        }

        // Set multipath handle if enabling
        XenAPI::Host::remove_from_other_config(sess, hostRef, MULTIPATH_HANDLE_KEY);
        if (m_enableMultipath)
        {
            XenAPI::Host::add_to_other_config(sess, hostRef, MULTIPATH_HANDLE_KEY,
                                             DEFAULT_MULTIPATH_HANDLE);
        }

        qDebug() << "EditMultipathAction: Multipath setting changed successfully";

    }
    catch (const std::exception& e)
    {
        qWarning() << "EditMultipathAction: Error changing multipath setting:" << e.what();
        
        // Try to re-plug PBDs even if setting multipath failed
        this->SetDescription("Re-plugging storage connections...");
        foreach (const QString& pbdRef, pluggedPBDs)
        {
            try
            {
                qDebug() << "EditMultipathAction: Re-plugging PBD" << pbdRef;
                XenAPI::PBD::plug(sess, pbdRef);
            }
            catch (const std::exception& plugError)
            {
                qWarning() << "EditMultipathAction: Failed to re-plug PBD" << pbdRef 
                          << ":" << plugError.what();
            }
        }

        this->setError(QString("Failed to change multipath setting: %1").arg(e.what()));
        return; 
    }

    // Step 3: Re-plug all PBDs that were previously plugged
    this->SetDescription("Re-plugging storage connections...");
    QString plugErrors;
    foreach (const QString& pbdRef, pluggedPBDs)
    {
        try
        {
            qDebug() << "EditMultipathAction: Re-plugging PBD" << pbdRef;
            XenAPI::PBD::plug(sess, pbdRef);
        }
        catch (const std::exception& e)
        {
            QString error = QString("Failed to re-plug PBD %1: %2").arg(pbdRef).arg(e.what());
            qWarning() << "EditMultipathAction:" << error;
            if (!plugErrors.isEmpty())
                plugErrors += "\n";
            plugErrors += error;
        }
    }

    if (!plugErrors.isEmpty())
    {
        this->setError(QString("Multipath setting changed but some storage connections could not be re-plugged:\n%1")
                     .arg(plugErrors));
        return;
    }

    qDebug() << "EditMultipathAction: All PBDs re-plugged successfully";
    this->SetDescription("Multipath setting changed successfully");
}
