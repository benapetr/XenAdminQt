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

#include "movevirtualdiskaction.h"
#include "xen/network/connection.h"
#include "xencache.h"
#include "xen/vdi.h"
#include "xen/vm.h"
#include "xen/sr.h"
#include "xen/xenapi/xenapi_VDI.h"
#include "xen/xenapi/xenapi_VM.h"
#include "xen/xenapi/xenapi_VBD.h"
#include "xen/xenapi/xenapi_SR.h"
#include <QDebug>

using namespace XenAPI;

MoveVirtualDiskAction::MoveVirtualDiskAction(XenConnection* connection,
                                             const QString& vdiRef,
                                             const QString& srRef,
                                             QObject* parent)
    : AsyncOperation(connection, QString("Moving Virtual Disk"), QString(), parent), m_vdiRef(vdiRef), m_srRef(srRef)
{
    QString vdiName = this->getVDIName();
    QString oldSR = this->getSRName(QString()); // Get current SR from VDI
    QString newSR = this->getSRName(srRef);

    this->SetTitle(QString("Moving Virtual Disk"));
    this->SetDescription(QString("Moving '%1' from '%2' to '%3'...")
                       .arg(vdiName)
                       .arg(oldSR)
                       .arg(newSR));

    // RBAC dependencies (matches C# MoveVirtualDiskAction)
    this->AddApiMethodToRoleCheck("vdi.destroy");
    this->AddApiMethodToRoleCheck("vdi.copy");

    const auto vdi = connection && connection->GetCache()
        ? connection->GetCache()->ResolveObject<::VDI>(this->m_vdiRef)
        : QSharedPointer<::VDI>();
    if (vdi && vdi->GetType() == "suspend")
        this->AddApiMethodToRoleCheck("vm.set_suspend_VDI");
}

void MoveVirtualDiskAction::run()
{
    try
    {
        Session* session = this->GetSession();
        if (!session)
        {
            throw std::runtime_error("No valid session");
        }
        XenCache* cache = this->GetConnection()->GetCache();
        const XenObjectLock lock({cache->ResolveObject(XenObjectType::VDI, this->m_vdiRef), cache->ResolveObject(XenObjectType::SR, this->m_srRef)});

        // Get VDI information
        QVariantMap vdiRecord = XenAPI::VDI::get_record(session, this->m_vdiRef);
        QString vdiType = vdiRecord.value("type").toString();
        const QString vdiName = this->getVDIName(); // Not known any more once the disk is deleted
        QVariantList vbdRefs = vdiRecord.value("VBDs").toList();

        this->SetPercentComplete(10);
        qDebug() << "Moving VDI" << this->m_vdiRef << "to SR" << this->m_srRef;

        // Step 1: Copy VDI to target SR
        this->SetDescription(QString("Copying '%1' to new storage...").arg(this->getVDIName()));
        QString taskRef = XenAPI::VDI::async_copy(session, this->m_vdiRef, this->m_srRef);
        if (taskRef.isEmpty())
        {
            throw std::runtime_error("Failed to start VDI copy task");
        }

        // Poll copy task to completion (10% to 60%)
        this->pollToCompletion(taskRef, 10, 60);

        // Get the new VDI reference from task GetResult
        QString newVdiRef = this->GetResult();
        if (newVdiRef.isEmpty())
        {
            throw std::runtime_error("Failed to get new VDI reference from task");
        }

        qDebug() << "VDI copied successfully, new ref:" << newVdiRef;

        // Step 2: If this is a suspend VDI, update the VM's suspend_VDI reference
        if (vdiType == "suspend")
        {
            this->SetDescription(QString("Updating suspend VDI reference..."));

            // Get all VMs and find the one with this VDI as suspend_VDI
            QVariantMap allVms = XenAPI::VM::get_all_records(session);

            for (auto it = allVms.begin(); it != allVms.end(); ++it)
            {
                QString vmRef = it.key();
                QVariantMap vmData = it.value().toMap();
                QString suspendVdiRef = vmData.value("suspend_VDI").toString();

                if (!suspendVdiRef.isEmpty() && suspendVdiRef == this->m_vdiRef)
                {
                    XenAPI::VM::set_suspend_VDI(session, vmRef, newVdiRef);
                    qDebug() << "Updated suspend_VDI for VM" << vmRef;
                    break;
                }
            }
        }

        this->SetPercentComplete(60);

        // Step 3: Attach the new disk wherever the old one was. C# deletes the old disk first, but then a VM
        // could end up without any.
        this->SetDescription(tr("Updating disk attachments..."));
        QStringList failures;
        for (const QVariant& vbdRefVar : vbdRefs)
        {
            const QString vbdRef = vbdRefVar.toString();
            QString vmRef;
            try
            {
                const QVariantMap oldVbd = XenAPI::VBD::get_record(session, vbdRef);
                vmRef = oldVbd.value("VM").toString();

                // The server refuses a record without the last three
                QVariantMap newVbd;
                for (const char* field : {"VM", "userdevice", "bootable", "mode", "type", "unpluggable", "other_config",
                                          "empty", "qos_algorithm_type", "qos_algorithm_params"})
                    newVbd[field] = oldVbd.value(field);
                newVbd["VDI"] = newVdiRef;

                if (oldVbd.value("currently_attached").toBool())
                    XenAPI::VBD::unplug(session, vbdRef);
                XenAPI::VBD::destroy(session, vbdRef); // A VM can't have two disks with the same device number
                XenAPI::VBD::create(session, newVbd);
            } catch (const std::exception& e)
            {
                qWarning() << "Failed to move VBD" << vbdRef << ":" << e.what();
                failures.append(tr("%1: %2").arg(this->getVMName(vmRef), QString::fromUtf8(e.what())));
            }
        }

        if (!failures.isEmpty())
        {
            throw std::runtime_error(tr("'%1' was copied to '%2', but the copy could not be attached to every VM. "
                                        "The original disk was not deleted.\n%3")
                                         .arg(vdiName, this->getSRName(this->m_srRef), failures.join('\n')).toStdString());
        }

        this->SetPercentComplete(80);

        // Step 4: Destroy original VDI
        this->SetDescription(tr("Removing old disk..."));
        XenAPI::VDI::destroy(session, this->m_vdiRef);
        qDebug() << "Original VDI destroyed:" << this->m_vdiRef;

        this->SetDescription(QString("'%1' moved successfully").arg(vdiName));
        this->SetPercentComplete(100);

        qDebug() << "VDI moved successfully";

    } catch (const std::exception& e)
    {
        qWarning() << "MoveVirtualDiskAction failed:" << e.what();
        throw;
    }
}

QString MoveVirtualDiskAction::getVDIName() const
{
    XenConnection* connection = this->GetConnection();
    const auto vdi = connection && connection->GetCache()
        ? connection->GetCache()->ResolveObject<::VDI>(this->m_vdiRef)
        : QSharedPointer<::VDI>();
    return vdi && !vdi->GetName().isEmpty() ? vdi->GetName() : this->m_vdiRef;
}

QString MoveVirtualDiskAction::getVMName(const QString& vmRef) const
{
    XenConnection* connection = this->GetConnection();
    const auto vm = connection && connection->GetCache()
        ? connection->GetCache()->ResolveObject<::VM>(vmRef)
        : QSharedPointer<::VM>();
    return vm && !vm->GetName().isEmpty() ? vm->GetName() : tr("Unknown VM");
}

QString MoveVirtualDiskAction::getSRName(const QString& srRef) const
{
    XenConnection* connection = this->GetConnection();
    XenCache* cache = connection ? connection->GetCache() : nullptr;
    QString actualSrRef = srRef;
    if (cache && actualSrRef.isEmpty())
    {
        const auto vdi = cache->ResolveObject<::VDI>(this->m_vdiRef);
        if (vdi)
            actualSrRef = vdi->SRRef();
    }
    const auto sr = cache ? cache->ResolveObject<::SR>(actualSrRef) : QSharedPointer<::SR>();
    return sr && !sr->GetName().isEmpty() ? sr->GetName()
        : (actualSrRef.isEmpty() ? QString("Unknown") : actualSrRef);
}
