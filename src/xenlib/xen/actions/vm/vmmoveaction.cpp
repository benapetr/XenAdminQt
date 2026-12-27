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

#include "vmmoveaction.h"
#include "../../vm.h"
#include "../../sr.h"
#include "../../host.h"
#include "../../vbd.h"
#include "../../vdi.h"
#include "../../network/connection.h"
#include "../../../xencache.h"
#include "../../xenapi/xenapi_VM.h"
#include "../../xenapi/xenapi_VDI.h"
#include "../../xenapi/xenapi_VBD.h"
#include <QDebug>

VMMoveAction::VMMoveAction(QSharedPointer<VM> vm,
                           const QMap<QString, QSharedPointer<SR>>& storageMapping,
                           QSharedPointer<Host> host,
                           QObject* parent)
    : AsyncOperation(QString("Moving VM '%1'").arg(vm ? vm->GetName() : ""),
                     QString(""),
                     parent)
    , m_vm(vm)
    , m_host(host)
    , m_sr(nullptr)
    , m_storageMapping(storageMapping)
{
    if (!this->m_vm)
        throw std::invalid_argument("VM cannot be null");

    this->m_connection = vm->GetConnection();

    if (!storageMapping.isEmpty())
        this->m_sr = storageMapping.first();

    // Set context objects
    SetVM(this->m_vm);
    if (this->m_host)
        SetHost(this->m_host);
    if (this->m_sr)
        SetSR(this->m_sr);

    AddApiMethodToRoleCheck("VM.copy");
    AddApiMethodToRoleCheck("VM.set_name_description");
    AddApiMethodToRoleCheck("VM.set_suspend_SR");
    AddApiMethodToRoleCheck("VM.destroy");
    AddApiMethodToRoleCheck("VDI.copy");
    AddApiMethodToRoleCheck("VDI.destroy");
    AddApiMethodToRoleCheck("VBD.create");
    AddApiMethodToRoleCheck("VBD.destroy");
}

VMMoveAction::VMMoveAction(QSharedPointer<VM> vm,
                           QSharedPointer<SR> sr,
                           QSharedPointer<Host> host,
                           QObject* parent)
    : VMMoveAction(vm, getStorageMapping(vm, sr), host, parent)
{
}

QMap<QString, QSharedPointer<SR>> VMMoveAction::getStorageMapping(QSharedPointer<VM> vm, QSharedPointer<SR> sr)
{
    QMap<QString, QSharedPointer<SR>> storageMapping;
    
    if (!vm || !sr)
        return storageMapping;

    XenConnection* connection = vm->GetConnection();
    if (!connection)
        return storageMapping;

    XenCache* cache = connection->GetCache();
    if (!cache)
        return storageMapping;

    // Get all VBDs for this VM
    QStringList vbdRefs = vm->GetVBDRefs();
    for (const QString& vbdRef : vbdRefs)
    {
        QSharedPointer<VBD> vbd = cache->ResolveObject<VBD>(vbdRef);
        if (!vbd || !vbd->IsValid())
            continue;

        QString vdiRef = vbd->GetVDIRef();
        if (!vdiRef.isEmpty())
            storageMapping[vdiRef] = sr;
    }

    return storageMapping;
}

void VMMoveAction::run()
{
    if (!this->m_vm || !this->m_connection)
    {
        setError("Invalid VM or connection");
        return;
    }

    XenCache* cache = this->m_connection->GetCache();
    if (!cache)
    {
        setError("No cache available");
        return;
    }

    // Move the progress bar above 0, it's more reassuring to see than a blank bar
    this->SetPercentComplete(this->GetPercentComplete() + 10);

    QStringList vbdRefs = this->m_vm->GetVBDRefs();
    if (vbdRefs.isEmpty())
    {
        this->SetPercentComplete(100);
        this->SetDescription("No disks to move");
        return;
    }

    int halfstep = 90 / (vbdRefs.count() * 2);
    QStringList failedVDIDestroys;

    for (const QString& vbdRef : vbdRefs)
    {
        if (this->IsCancelled())
        {
            this->setError("Operation cancelled");
            return;
        }

        QSharedPointer<VBD> oldVBD = cache->ResolveObject<VBD>(vbdRef);
        if (!oldVBD || !oldVBD->IsValid())
            continue;

        // Only move VBDs that are owned by this VM (check other_config["owner"])
        QVariantMap otherConfig = oldVBD->GetOtherConfig();
        bool isOwner = otherConfig.contains("owner");
        if (!isOwner)
            continue;

        QString vdiRef = oldVBD->GetVDIRef();
        if (vdiRef.isEmpty())
            continue;

        // Check if we have a target SR for this VDI
        QSharedPointer<SR> targetSR = this->m_storageMapping.value(vdiRef, nullptr);
        if (!targetSR)
            continue;

        QSharedPointer<VDI> curVdi = cache->ResolveObject<VDI>(vdiRef);
        if (!curVdi || !curVdi->IsValid())
            continue;

        // Skip if VDI is already on the target SR
        QString currentSRRef = curVdi->SRRef();
        if (currentSRRef == targetSR->OpaqueRef())
            continue;

        // Get SR names for user feedback
        QSharedPointer<SR> currentSR = cache->ResolveObject<SR>(currentSRRef);
        QString currentSRName = currentSR && currentSR->IsValid() ? currentSR->GetName() : "Unknown";
        QString targetSRName = targetSR->GetName();
        QString vdiName = curVdi->GetName();

        this->SetDescription(QString("Moving VDI '%1' from '%2' to '%3'")
                         .arg(vdiName)
                         .arg(currentSRName)
                         .arg(targetSRName));

        // Copy VDI to new SR
        QString taskRef = XenAPI::VDI::async_copy(GetSession(), vdiRef, targetSR->OpaqueRef());
        
        if (taskRef.isEmpty())
        {
            setError(QString("Failed to copy VDI '%1'").arg(vdiName));
            return;
        }

        this->pollToCompletion(taskRef, this->GetPercentComplete(), this->GetPercentComplete() + halfstep);

        // Get the new VDI ref from the task GetResult
        QString newVDIRef = GetResult();
        if (newVDIRef.isEmpty())
        {
            setError("Failed to get new VDI reference");
            return;
        }

        this->replaceDisk(vbdRef, vdiRef, newVDIRef, vdiName);

        // Try to destroy the old VDI
        try
        {
            XenAPI::VDI::destroy(GetSession(), vdiRef);
        }
        catch (...)
        {
            qWarning() << "Failed to destroy old VDI" << vdiRef;
            failedVDIDestroys.append(vdiRef);
        }

        this->SetPercentComplete(this->GetPercentComplete() + halfstep);
    }

    this->SetDescription(QString());

    // Set suspend SR if specified
    if (this->m_sr)
        XenAPI::VM::set_suspend_SR(GetSession(), this->m_vm->OpaqueRef(), this->m_sr->OpaqueRef());

    if (!failedVDIDestroys.isEmpty())
    {
        this->setError(QString("Failed to destroy old VDIs for VM '%1'").arg(this->m_vm->GetName()));
        return;
    }

    this->SetPercentComplete(100);
    this->SetDescription("Moved");
}

void VMMoveAction::replaceDisk(const QString& vbdRef, const QString& oldVdiRef, const QString& newVdiRef, const QString& vdiName)
{
    // C# deletes the old disk first. This way the VM keeps it if the copy can't be attached.
    QVariantMap vbd;
    bool detached = false;
    try
    {
        const QVariantMap oldVbd = XenAPI::VBD::get_record(GetSession(), vbdRef);
        for (const char* field : {"VM", "userdevice", "bootable", "mode", "type", "unpluggable", "other_config",
                                  "empty", "qos_algorithm_type", "qos_algorithm_params"}) // The server needs all of them
            vbd[field] = oldVbd.value(field);

        XenAPI::VBD::destroy(GetSession(), vbdRef); // A VM can't have two disks with the same device number
        detached = true;
        vbd["VDI"] = newVdiRef;
        XenAPI::VBD::create(GetSession(), vbd);
    } catch (const std::exception& e)
    {
        const QString error = QString::fromUtf8(e.what());
        qWarning() << "Failed to replace the disk" << oldVdiRef << "by its copy:" << error;
        try
        {
            if (detached)
            {
                vbd["VDI"] = oldVdiRef;
                XenAPI::VBD::create(GetSession(), vbd);
            }
        } catch (const std::exception& restoreError)
        {
            qWarning() << "Failed to attach the original disk again:" << restoreError.what();
            // The copy is kept as well: if the answer was lost, it may be attached
            throw std::runtime_error(tr("'%1' was copied, but the copy could not be attached, and the original disk could not be "
                                        "attached again. Neither of them was deleted.\n%2").arg(vdiName, error).toStdString());
        }

        try
        {
            XenAPI::VDI::destroy(GetSession(), newVdiRef);
        } catch (const std::exception& cleanupError)
        {
            qWarning() << "Failed to destroy the copy" << newVdiRef << ":" << cleanupError.what();
        }
        throw std::runtime_error(tr("The copy of '%1' could not be attached. The VM still uses the original disk.\n%2")
                                     .arg(vdiName, error).toStdString());
    }
}
