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

#include "dractions.h"
#include "../sr/srprobeaction.h"
#include "../vm/vmstartaction.h"
#include "../../failure.h"
#include "../../host.h"
#include "../../pool.h"
#include "../../session.h"
#include "../../sr.h"
#include "../../vm.h"
#include "../../network/connection.h"
#include "../../xenapi/vm_appliance.h"
#include "../../xenapi/xenapi_DR_task.h"
#include "../../xenapi/xenapi_PBD.h"
#include "../../xenapi/xenapi_SR.h"
#include "../../xenapi/xenapi_VBD.h"
#include "../../xenapi/xenapi_VDI.h"
#include "../../xenapi/xenapi_VM.h"
#include "../../../xencache.h"
#include <QDebug>
#include <QXmlStreamReader>
#include <stdexcept>

namespace
{
    [[noreturn]] void fail(const QString& message)
    {
        throw std::runtime_error(message.toStdString());
    }

    bool isGone(const Failure& failure)
    {
        const QString code = failure.errorDescription().value(0);
        return code == Failure::HANDLE_INVALID || code == "UUID_INVALID";
    }

    QSharedPointer<Host> coordinator(XenConnection* connection)
    {
        const QSharedPointer<Pool> pool = connection->GetCache()->GetPoolOfOne();
        const QSharedPointer<Host> host = pool ? connection->GetCache()->ResolveObject<Host>(pool->GetMasterHostRef()) : QSharedPointer<Host>();
        if (!host)
            fail(AsyncOperation::tr("The connection to the pool was lost."));
        return host;
    }
}

// ---------------------------------------------------------------------------------------------------------------------

DrGetSupportedSrsAction::DrGetSupportedSrsAction(XenConnection* connection, QObject* parent)
    : AsyncOperation(connection, tr("Checking storage"), tr("Checking which storage supports disaster recovery..."), true, parent)
{
}

void DrGetSupportedSrsAction::run()
{
    const QStringList srRefs = this->GetConnection()->GetCache()->GetAllRefs(XenObjectType::SR);
    for (int i = 0; i < srRefs.size(); ++i)
    {
        this->checkCancelled();
        try
        {
            XenAPI::SR::assert_supports_database_replication(this->GetSession(), srRefs.at(i));
            this->m_srRefs.append(srRefs.at(i));
        } catch (const Failure& failure)
        {
            // C# SR.SupportsDatabaseReplication: this is how the server says no
            qDebug() << "DrGetSupportedSrsAction:" << srRefs.at(i) << "is not supported:" << failure.errorDescription().value(0);
        }
        this->SetPercentComplete((i + 1) * 100 / srRefs.size());
    }
}

// ---------------------------------------------------------------------------------------------------------------------

DrFindSrsAction::DrFindSrsAction(XenConnection* connection, const QString& srType, const QVariantMap& deviceConfig, QObject* parent)
    : AsyncOperation(connection, tr("Finding storage repositories"), tr("Looking for storage repositories..."), true, parent),
      m_srType(srType), m_deviceConfig(deviceConfig)
{
    this->AddApiMethodToRoleCheck("SR.probe");
}

QStringList DrFindSrsAction::getHbaScsiIds(const QString& coordinatorRef)
{
    // C# FibreChannelProbeAction: without a device, the storage driver lists the devices in the error it returns
    QString xml;
    try
    {
        const QString task = XenAPI::SR::async_probe(this->GetSession(), coordinatorRef, QVariantMap(), "lvmohba", QVariantMap());
        this->pollToCompletion(task, 0, 10);
        xml = this->GetResult();
    } catch (const Failure& failure)
    {
        const QStringList& error = failure.errorDescription();
        if (error.value(0) != "SR_BACKEND_FAILURE_90" && error.value(0) != "SR_BACKEND_FAILURE_107")
            throw;
        xml = error.value(3);
    }

    QStringList result;
    QXmlStreamReader reader(xml.trimmed());
    while (!reader.atEnd())
    {
        if (reader.readNext() != QXmlStreamReader::StartElement || reader.name().toString() != "SCSIid")
            continue;
        const QString scsiId = reader.readElementText().trimmed();
        if (!scsiId.isEmpty() && !result.contains(scsiId))
            result.append(scsiId);
    }
    return result;
}

void DrFindSrsAction::run()
{
    const QSharedPointer<Host> host = coordinator(this->GetConnection());
    QList<QVariantMap> configs;
    if (this->m_srType == "lvmohba")
    {
        for (const QString& scsiId : this->getHbaScsiIds(host->OpaqueRef()))
            configs.append(QVariantMap{{"SCSIid", scsiId}});
    } else
    {
        configs.append(this->m_deviceConfig);
    }

    QStringList errors;
    for (int i = 0; i < configs.size(); ++i)
    {
        this->checkCancelled();
        SrProbeAction probe(this->GetConnection(), host.data(), this->m_srType, configs.at(i), QVariantMap{{"metadata", "true"}});
        probe.RunSync(this->GetSession());
        if (!probe.IsCompleted())
        {
            qWarning() << "DrFindSrsAction: probing a device failed:" << probe.GetErrorMessage();
            errors.append(probe.GetErrorMessage());
        }

        DrDevice device{this->m_srType, configs.at(i), {}};
        for (const QVariant& found : probe.discoveredSRs())
        {
            const QVariantMap record = found.toMap();
            device.srs.append({record.value("uuid").toString(), record.value("name_label").toString(),
                               record.value("name_description").toString(), record.value("pool_metadata_detected").toBool()});
        }
        if (!device.srs.isEmpty())
            this->m_devices.append(device);
        this->SetPercentComplete(10 + (i + 1) * 90 / configs.size());
    }

    // Some of the devices may well have something else on them
    if (this->m_devices.isEmpty() && !errors.isEmpty())
        fail(errors.first());
}

// ---------------------------------------------------------------------------------------------------------------------

DrTaskCreateAction::DrTaskCreateAction(XenConnection* connection, const DrDevice& device, QObject* parent)
    : AsyncOperation(connection, tr("Prepare Storage Repositories"), tr("Preparing Storage Repositories"), parent), m_device(device)
{
    this->AddApiMethodToRoleCheck("DR_task.async_create");
}

void DrTaskCreateAction::run()
{
    QStringList uuids;
    for (const DrSrInfo& sr : this->m_device.srs)
        uuids.append(sr.uuid);
    this->pollToCompletion(XenAPI::DR_task::async_create(this->GetSession(), this->m_device.srType, this->m_device.deviceConfig, uuids));
    this->m_taskRef = this->GetResult();

    try
    {
        this->m_srRefs = XenAPI::DR_task::get_record(this->GetSession(), this->m_taskRef).value("introduced_SRs").toStringList();
    } catch (const std::exception& e)
    {
        // The task is there, and must not get lost because of this
        qWarning() << "DrTaskCreateAction: could not get the attached SRs:" << e.what();
    }
    this->SetDescription(tr("Storage Repositories prepared"));
}

DrTaskDestroyAction::DrTaskDestroyAction(XenConnection* connection, const QString& taskRef, const QString& srNames, QObject* parent)
    : AsyncOperation(connection, srNames.isEmpty() ? tr("DR cleanup") : tr("DR cleanup (%1)").arg(srNames), tr("Performing DR cleanup..."), parent),
      m_taskRef(taskRef)
{
    this->AddApiMethodToRoleCheck("DR_task.destroy");
}

void DrTaskDestroyAction::run()
{
    XenAPI::DR_task::destroy(this->GetSession(), this->m_taskRef);
    this->SetDescription(tr("DR cleanup completed"));
}

// ---------------------------------------------------------------------------------------------------------------------

DrLoadMetadataAction::DrLoadMetadataAction(XenConnection* connection, const QStringList& srUuids, QObject* parent)
    : AsyncOperation(connection, tr("Load VM configuration data"), tr("Looking for VM configuration data..."), true, parent), m_srUuids(srUuids)
{
    for (const char* method : {"VDI.open_database", "Session.get_record", "Pool.get_all_records", "VM_appliance.get_all_records", "VM.get_all_records"})
        this->AddApiMethodToRoleCheck(method);
}

void DrLoadMetadataAction::run()
{
    // Asks the server, because the cache may not have the SRs yet that were just attached
    XenAPI::Session* session = this->GetSession();
    const QVariantMap vdis = XenAPI::VDI::get_all_records_where(session, "field \"type\" = \"metadata\"");

    int done = 0;
    for (auto it = vdis.constBegin(); it != vdis.constEnd(); ++it, ++done)
    {
        this->checkCancelled();
        this->SetPercentComplete(done * 100 / vdis.size());
        const QVariantMap vdi = it.value().toMap();
        if (!vdi.value("metadata_latest").toBool())
            continue;
        const QVariantMap sr = XenAPI::SR::get_record(session, vdi.value("SR").toString());
        if (!this->m_srUuids.contains(sr.value("uuid").toString()))
            continue;

        DrPoolMetadata metadata;
        metadata.vdiRef = it.key();
        metadata.srName = sr.value("name_label").toString();
        this->SetDescription(tr("Loading VM configuration data from SR '%1'").arg(metadata.srName));
        try
        {
            bool inUse = false;
            const QStringList vbds = vdi.value("VBDs").toStringList();
            for (const QString& vbd : vbds)
                inUse = inUse || XenAPI::VBD::get_record(session, vbd).value("currently_attached").toBool();
            if (inUse)
            {
                // The pool itself writes to it
                qDebug() << "DrLoadMetadataAction: skipping" << it.key() << "which is in use";
                continue;
            }

            DrDatabase(session, metadata.vdiRef).Read(metadata);
            if (!metadata.appliances.isEmpty() || !metadata.vms.isEmpty())
                this->m_pools.append(metadata);
        } catch (const std::exception& e)
        {
            this->m_errors.append(QString("%1: %2").arg(metadata.srName, QString::fromUtf8(e.what())));
        }
    }
    this->SetDescription(tr("VM configuration data loaded"));
}

// ---------------------------------------------------------------------------------------------------------------------

DrRecoverAction::DrRecoverAction(XenConnection* connection, const DrPoolMetadata& selection, QObject* parent)
    : AsyncOperation(connection, tr("Recover vApps and VMs of pool '%1'").arg(selection.poolName), tr("Recovering"), parent), m_selection(selection)
{
    for (const char* method : {"VDI.open_database", "VM.async_recover", "VM_appliance.async_recover"})
        this->AddApiMethodToRoleCheck(method);
}

void DrRecoverAction::run()
{
    const DrDatabase database(this->GetSession(), this->m_selection.vdiRef);
    const QList<DrObject> objects = this->m_selection.GetRecoverables();
    QStringList errors;
    for (int i = 0; i < objects.size(); ++i)
    {
        this->checkCancelled();
        const DrObject& object = objects.at(i);
        this->SetDescription(tr("Recovering %1").arg(object.GetTitle()));
        emit this->ObjectStarted(object.ref);
        QString error;
        try
        {
            this->pollToCompletion(database.Recover(object), i * 100.0 / objects.size(), (i + 1) * 100.0 / objects.size());
        } catch (const Failure& failure)
        {
            error = failure.message();
            errors.append(tr("%1: %2").arg(object.GetTitle(), error));
        }
        emit this->ObjectFinished(object.ref, error);
    }

    if (!errors.isEmpty())
        fail(errors.join('\n'));
    this->SetDescription(tr("Recovered"));
}

// ---------------------------------------------------------------------------------------------------------------------

DrStartAction::DrStartAction(XenConnection* connection,
                             const QStringList& vmUuids,
                             const QStringList& applianceUuids,
                             bool paused,
                             VMStartAbstractAction::WarningDialogHAInvalidConfig warningDialogHAInvalidConfig,
                             VMStartAbstractAction::StartDiagnosisForm startDiagnosisForm,
                             QObject* parent)
    : AsyncOperation(connection, tr("Start VMs and vApps"), QString(), parent),
      m_vmUuids(vmUuids), m_applianceUuids(applianceUuids), m_paused(paused),
      m_warningDialogHAInvalidConfig(warningDialogHAInvalidConfig), m_startDiagnosisForm(startDiagnosisForm)
{
    if (!vmUuids.isEmpty())
        this->AddApiMethodToRoleCheck("VM.start");
    if (!applianceUuids.isEmpty())
        this->AddApiMethodToRoleCheck("VM_appliance.start");
}

void DrStartAction::startVm(const QString& uuid)
{
    const QString ref = XenAPI::VM::get_by_uuid(this->GetSession(), uuid);
    if (this->m_paused)
    {
        this->pollToCompletion(XenAPI::VM::async_start(this->GetSession(), ref, true, false));
        return;
    }

    // It was only just recovered
    const QSharedPointer<VM> vm = this->GetConnection()->WaitForCacheObject<VM>("vm", ref, 60000, [this]() { return this->IsCancelRequested(); });
    this->checkCancelled();
    if (!vm)
        fail(tr("The VM can't be found."));
    this->SetDescription(tr("Starting VM '%1'").arg(vm->GetName()));
    VMStartAction action(vm, this->m_warningDialogHAInvalidConfig, this->m_startDiagnosisForm);
    action.RunSync(this->GetSession());
    if (!action.IsCompleted())
        fail(QString("%1: %2").arg(vm->GetName(), action.IsCancelled() ? tr("Cancelled") : action.GetErrorMessage()));
}

void DrStartAction::startAppliance(const QString& uuid)
{
    const QString ref = XenAPI::VM_appliance::get_by_uuid(this->GetSession(), uuid);
    this->pollToCompletion(XenAPI::VM_appliance::async_start(this->GetSession(), ref, this->m_paused));
}

void DrStartAction::run()
{
    const int total = this->m_vmUuids.size() + this->m_applianceUuids.size();
    if (total == 0)
        fail(tr("There are no VMs or vApps to start"));

    QStringList errors;
    for (int i = 0; i < total; ++i)
    {
        this->checkCancelled();
        this->SetPercentComplete(i * 100 / total);
        this->SetDescription(tr("Starting %1 of %2").arg(i + 1).arg(total));
        try
        {
            if (i < this->m_vmUuids.size())
                this->startVm(this->m_vmUuids.at(i));
            else
                this->startAppliance(this->m_applianceUuids.at(i - this->m_vmUuids.size()));
        } catch (const CancelledException&)
        {
            throw;
        } catch (const std::exception& e)
        {
            errors.append(QString::fromUtf8(e.what()));
        }
    }

    if (!errors.isEmpty())
        fail(errors.join('\n'));
    this->SetDescription(tr("Started"));
}

// ---------------------------------------------------------------------------------------------------------------------

DrDestroyVmsAction::DrDestroyVmsAction(XenConnection* connection, const QStringList& vmUuids, const QStringList& applianceUuids, QObject* parent)
    : AsyncOperation(connection, applianceUuids.isEmpty() ? tr("Delete VMs") : tr("Delete VMs and vApps"), tr("Deleting VMs"), parent),
      m_vmUuids(vmUuids), m_applianceUuids(applianceUuids)
{
    this->AddApiMethodToRoleCheck("VM.hard_shutdown");
    this->AddApiMethodToRoleCheck("VM.destroy");
    if (!applianceUuids.isEmpty())
        this->AddApiMethodToRoleCheck("VM_appliance.destroy");
}

void DrDestroyVmsAction::destroyVm(const QString& ref)
{
    try
    {
        const QVariantMap record = XenAPI::VM::get_record(this->GetSession(), ref);
        const QString powerState = record.value("power_state").toString();
        if (powerState == "Suspended")
            XenAPI::VM::power_state_reset(this->GetSession(), ref); // A shutdown would delete the image
        else if (powerState != "Halted")
            XenAPI::VM::hard_shutdown(this->GetSession(), ref);

        const QStringList snapshots = record.value("snapshots").toStringList();
        for (const QString& snapshot : snapshots)
            this->destroyVm(snapshot);
        XenAPI::VM::destroy(this->GetSession(), ref); // With its virtual devices
    } catch (const Failure& failure)
    {
        if (!isGone(failure))
            throw;
    }
}

void DrDestroyVmsAction::run()
{
    QStringList errors;
    const int total = this->m_vmUuids.size() + this->m_applianceUuids.size();
    for (int i = 0; i < total; ++i)
    {
        this->SetPercentComplete(i * 100 / total);
        try
        {
            if (i < this->m_vmUuids.size())
            {
                this->destroyVm(XenAPI::VM::get_by_uuid(this->GetSession(), this->m_vmUuids.at(i)));
                continue;
            }
            const QString appliance = XenAPI::VM_appliance::get_by_uuid(this->GetSession(), this->m_applianceUuids.at(i - this->m_vmUuids.size()));
            const QStringList vms = XenAPI::VM_appliance::get_VMs(this->GetSession(), appliance);
            for (const QString& vm : vms)
                this->destroyVm(vm);
            XenAPI::VM_appliance::destroy(this->GetSession(), appliance);
        } catch (const Failure& failure)
        {
            if (!isGone(failure))
                errors.append(failure.message());
        }
    }

    if (!errors.isEmpty())
        fail(errors.join('\n'));
    this->SetDescription(tr("Deleted"));
}

// ---------------------------------------------------------------------------------------------------------------------

DrForgetSrsAction::DrForgetSrsAction(XenConnection* connection, const QStringList& srRefs, QObject* parent)
    : AsyncOperation(connection, tr("Forgetting SRs"), tr("Forgetting SRs"), parent), m_srRefs(srRefs)
{
    this->AddApiMethodToRoleCheck("PBD.unplug");
    this->AddApiMethodToRoleCheck("SR.forget");
}

void DrForgetSrsAction::forgetSr(const QString& ref)
{
    const QVariantMap record = XenAPI::SR::get_record(this->GetSession(), ref);
    this->SetDescription(tr("Forgetting SR '%1'").arg(record.value("name_label").toString()));

    // The coordinator comes last, as in DetachSrAction
    const QString coordinatorRef = coordinator(this->GetConnection())->OpaqueRef();
    QStringList attached;
    const QStringList pbds = record.value("PBDs").toStringList();
    for (const QString& pbd : pbds)
    {
        const QVariantMap pbdRecord = XenAPI::PBD::get_record(this->GetSession(), pbd);
        if (!pbdRecord.value("currently_attached").toBool())
            continue;
        if (pbdRecord.value("host").toString() == coordinatorRef)
            attached.append(pbd);
        else
            attached.prepend(pbd);
    }
    for (const QString& pbd : attached)
        XenAPI::PBD::unplug(this->GetSession(), pbd);
    XenAPI::SR::forget(this->GetSession(), ref);
}

void DrForgetSrsAction::run()
{
    QStringList errors;
    for (int i = 0; i < this->m_srRefs.size(); ++i)
    {
        this->SetPercentComplete(i * 100 / this->m_srRefs.size());
        try
        {
            this->forgetSr(this->m_srRefs.at(i));
        } catch (const Failure& failure)
        {
            if (!isGone(failure))
                errors.append(failure.message());
        }
    }
    if (!errors.isEmpty())
        fail(errors.join('\n'));
    this->SetDescription(tr("SRs forgotten"));
}
