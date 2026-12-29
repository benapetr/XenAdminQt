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

#include "vbdeditaction.h"
#include "../../xenapi/xenapi_VBD.h"
#include "../../xenapi/xenapi_VM.h"
#include "../../session.h"
#include <QVariantMap>
#include <stdexcept>

VbdEditAction::VbdEditAction(const QString& vbdRef,
                             const QString& vbdMode,
                             int priority,
                             bool changeDevicePosition,
                             const QString& otherVbdRef,
                             const QString& devicePosition,
                             bool suppressHistory,
                             QObject* parent)
    : AsyncOperation(tr("Edit VBD"),
                     tr("Editing virtual block device settings..."),
                     suppressHistory,
                     parent)
    , vbdRef_(vbdRef)
    , vbdMode_(vbdMode)
    , priority_(priority)
    , changeDevicePosition_(changeDevicePosition)
    , otherVbdRef_(otherVbdRef)
    , devicePosition_(devicePosition)
{
    // Register API methods for RBAC checks
    this->AddApiMethodToRoleCheck("VBD.set_mode");
    this->AddApiMethodToRoleCheck("VBD.set_qos_algorithm_params");
    this->AddApiMethodToRoleCheck("VBD.set_userdevice");
    this->AddApiMethodToRoleCheck("VBD.plug");
    this->AddApiMethodToRoleCheck("VBD.unplug");
}

void VbdEditAction::run()
{
    XenAPI::Session* session = this->GetSession();
    if (!session || !session->IsLoggedIn())
    {
        this->setError("Not connected to XenServer");
        return;
    }

    if (this->changeDevicePosition_ && this->devicePosition_.isEmpty())
    {
        this->setError(tr("The new position of the disk is not known."));
        return;
    }

    try
    {
        // Get VBD current settings via XenAPI
        QString currentMode = XenAPI::VBD::get_mode(session, this->vbdRef_);
        QVariantMap qosParams = XenAPI::VBD::get_qos_algorithm_params(session, this->vbdRef_);
        
        // Step 1: Set VBD mode if changed
        if (this->vbdMode_ != currentMode)
        {
            XenAPI::VBD::set_mode(session, this->vbdRef_, this->vbdMode_);
        }

        // Step 2: Set IO priority if changed
        int currentPriority = 0;
        if (qosParams.contains("class"))
        {
            currentPriority = qosParams["class"].toInt();
        }
        
        if (this->priority_ != currentPriority)
        {
            // Prepare QoS params
            QVariantMap newQosParams;
            newQosParams["class"] = QString::number(this->priority_);
            newQosParams["sched"] = "be";  // best-effort scheduling

            // Set algorithm type and params
            XenAPI::VBD::set_qos_algorithm_type(session, this->vbdRef_, "ionice");
            XenAPI::VBD::set_qos_algorithm_params(session, this->vbdRef_, newQosParams);
        }

        // Step 3: Change device position if requested
        if (this->changeDevicePosition_)
        {
            // With another disk, the two swap their positions
            QList<QPair<QString, QString>> positions;
            if (!this->otherVbdRef_.isEmpty())
                positions.append({this->otherVbdRef_, XenAPI::VBD::get_userdevice(session, this->vbdRef_)});
            positions.append({this->vbdRef_, this->devicePosition_});
            this->setUserDevices(positions);
        }

        this->SetPercentComplete(100);
    }
    catch (const std::exception& e)
    {
        this->setError(QString("Failed to edit VBD: %1").arg(e.what()));
    }
}

void VbdEditAction::setUserDevices(const QList<QPair<QString, QString>>& positions)
{
    XenAPI::Session* session = this->GetSession();
    const bool running = XenAPI::VM::get_power_state(session, XenAPI::VBD::get_VM(session, this->vbdRef_)) == "Running";

    // Unlike C#, what is unplugged here is always plugged in again, also if the guest doesn't release the other disk
    QStringList unplugged;
    QString error;
    try
    {
        for (const QPair<QString, QString>& position : positions)
        {
            if (running && XenAPI::VBD::get_currently_attached(session, position.first) &&
                XenAPI::VBD::get_allowed_operations(session, position.first).contains("unplug"))
            {
                XenAPI::VBD::unplug(session, position.first);
                unplugged.append(position.first);
            }
        }
        for (const QPair<QString, QString>& position : positions)
            XenAPI::VBD::set_userdevice(session, position.first, position.second);
    } catch (const std::exception& e)
    {
        error = QString::fromUtf8(e.what());
    }

    for (const QString& vbdRef : unplugged)
    {
        try
        {
            XenAPI::VBD::plug(session, vbdRef);
        } catch (const std::exception& e)
        {
            if (error.isEmpty())
                error = tr("The disk could not be plugged in again: %1").arg(QString::fromUtf8(e.what()));
        }
    }

    if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
}
