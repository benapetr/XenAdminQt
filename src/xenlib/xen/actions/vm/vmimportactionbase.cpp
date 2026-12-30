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

#include "vmimportactionbase.h"
#include "../../xenapi/xenapi_VM.h"
#include "../../xenapi/xenapi_VDI.h"
#include "../../xenapi/xenapi_VBD.h"
#include "../../xenapi/xenapi_VIF.h"
#include "../../xenapi/xenapi_Task.h"
#include "../../xenapi/xenapi_SR.h"
#include "../../session.h"
#include "../../failure.h"
#include "../../xenobject.h"
#include "../../network/connection.h"
#include "../../network/httpclient.h"
#include "../../../utils/vhdfile.h"
#include <QFileInfo>
#include <QDebug>
#include <QThread>

// ─── Constructor ─────────────────────────────────────────────────────────────

VmImportActionBase::VmImportActionBase(XenConnection* connection,
                                       const QString& title,
                                       const QString& description,
                                       QObject* parent)
    : AsyncOperation(connection, title, description, parent)
{
}

// ─── step ────────────────────────────────────────────────────────────────────

void VmImportActionBase::step(const QString& failure, const std::function<void()>& work) const
{
    try
    {
        work();
    } catch (const CancelledException&)
    {
        throw;
    } catch (const std::exception& e)
    {
        throw std::runtime_error(QString("%1: %2").arg(failure, QString::fromUtf8(e.what())).toStdString());
    }
}

// ─── createVm ────────────────────────────────────────────────────────────────

QString VmImportActionBase::createVm(const QVariantMap& vmRecord, const QString& /*applianceRef*/)
{
    XenAPI::Session* session = this->GetSession();
    this->m_uploadedVdiRefs.clear(); // They belong to the VM before this one

    // The server refuses a record without these, so start with C# new VM()
    QVariantMap record;
    for (const char* field : {"name_label", "name_description", "PV_bootloader", "PV_kernel", "PV_ramdisk", "PV_args", "PV_bootloader_args",
                              "PV_legacy_args", "HVM_boot_policy", "PCI_bus", "recommendations"})
        record[field] = QString("");
    for (const char* field : {"VCPUs_params", "HVM_boot_params", "platform", "other_config"})
        record[field] = QVariantMap();
    record["user_version"]  = 1;
    record["is_a_template"] = false;
    record["affinity"]      = QString(XENOBJECT_NULL);
    for (auto it = vmRecord.constBegin(); it != vmRecord.constEnd(); ++it)
        record[it.key()] = it.value();

    const QString vmRef = XenAPI::VM::create(session, record);
    if (vmRef.isEmpty())
        throw std::runtime_error("VM.create returned an empty reference");
    qDebug() << "VmImportActionBase: created VM" << vmRef;
    return vmRef;
}

// ─── uploadDisk ──────────────────────────────────────────────────────────────

QString VmImportActionBase::uploadDisk(const QString& srRef,
                                       const QString& diskLabel,
                                       const QString& diskFilePath,
                                       qint64 virtualSizeBytes,
                                       int progressStart,
                                       int progressEnd)
{
    XenAPI::Session* session = this->GetSession();

    // The disk must have room for the whole image, not only for what the file contains (C# uses vhdDisk.Capacity)
    if (virtualSizeBytes <= 0)
        virtualSizeBytes = VhdFile::VirtualSize(diskFilePath);
    if (virtualSizeBytes <= 0)
    {
        QFileInfo fi(diskFilePath);
        virtualSizeBytes = fi.size();
    }

    // Create the target VDI
    QVariantMap vdiRecord;
    vdiRecord["name_label"]       = diskLabel;
    vdiRecord["name_description"] = QString("Imported from %1")
                                        .arg(QFileInfo(this->m_sourcePath).fileName());
    vdiRecord["SR"]               = srRef;
    vdiRecord["virtual_size"]     = virtualSizeBytes;
    vdiRecord["type"]             = QString("user");
    vdiRecord["sharable"]         = false;
    vdiRecord["read_only"]        = false;
    vdiRecord["other_config"]     = QVariantMap();

    const QString vdiRef = XenAPI::VDI::create(session, vdiRecord);
    if (vdiRef.isEmpty())
        throw std::runtime_error("VDI.create returned an empty reference");
    qDebug() << "VmImportActionBase: created VDI" << vdiRef;

    this->m_uploadedVdiRefs.append(vdiRef);

    try
    {
        // Determine target host address
        QString hostAddr;
        if (this->GetConnection())
            hostAddr = this->GetConnection()->GetHostname();

        // Create a task to track the upload
        const QString taskRef = XenAPI::Task::Create(session, "import_raw_vdi_task", hostAddr);
        this->SetRelatedTaskRef(taskRef);

        // Build HTTP PUT query parameters matching /import_raw_vdi endpoint
        QMap<QString, QString> queryParams;
        queryParams["session_id"] = session->GetSessionID();
        queryParams["task_id"]    = taskRef;
        queryParams["vdi"]        = vdiRef;
        queryParams["format"]     = "vhd";

        // Upload via HTTP PUT
        HttpClient http(this);
        int lastPct = progressStart;
        const bool uploadOk = http.putFile(
            diskFilePath,
            hostAddr,
            "/import_raw_vdi",
            queryParams,
            [this, progressStart, progressEnd, &lastPct](int pct)
            {
                const int mapped = progressStart +
                    static_cast<int>(pct / 100.0 * (progressEnd - progressStart));
                if (mapped != lastPct)
                {
                    lastPct = mapped;
                    this->SetPercentComplete(mapped);
                }
            },
            [this]() -> bool { return this->IsCancelRequested(); }
        );

        if (!http.WasAccepted())
        {
            this->destroyUnstartedTask(taskRef);
            this->checkCancelled();
            throw std::runtime_error(http.lastError().toStdString());
        }

        this->pollToCompletion(taskRef, progressStart, progressEnd, false);
        this->SetRelatedTaskRef(QString()); // clear after upload completes

        // The task decides, not the transfer. It ends with the disk as its result; polling alone would also
        // end without an error if the connection was lost.
        if (!uploadOk && this->GetResult() != vdiRef)
            throw std::runtime_error(http.lastError().toStdString());
    } catch (...)
    {
        this->destroyDisk(vdiRef);
        this->checkCancelled(); // Whatever the server says about an upload that ended because of it
        throw;
    }

    return vdiRef;
}

// ─── attachDisk ──────────────────────────────────────────────────────────────

void VmImportActionBase::attachDisk(const QString& vmRef,
                                    const QString& vdiRef,
                                    bool bootable,
                                    const QString& mode,
                                    const QString& type)
{
    XenAPI::Session* session = this->GetSession();

    // Determine the next available device slot
    QVariant allowedDevices = XenAPI::VM::get_allowed_VBD_devices(session, vmRef);
    QString userDevice = "0";
    if (allowedDevices.canConvert<QVariantList>())
    {
        const QVariantList devices = allowedDevices.toList();
        if (!devices.isEmpty())
            userDevice = devices.first().toString();
    }

    QVariantMap vbdRecord;
    vbdRecord["VM"]           = vmRef;
    vbdRecord["VDI"]          = vdiRef;
    vbdRecord["userdevice"]   = userDevice;
    vbdRecord["bootable"]     = bootable;
    vbdRecord["mode"]         = mode;
    vbdRecord["type"]         = type;
    vbdRecord["empty"]        = false;
    vbdRecord["other_config"] = QVariantMap({ {"owner", "true"} });
    // The server refuses a record without these
    vbdRecord["qos_algorithm_type"]   = QString("");
    vbdRecord["qos_algorithm_params"] = QVariantMap();

    const QString vbdRef = XenAPI::VBD::create(session, vbdRecord);
    qDebug() << "VmImportActionBase: created VBD" << vbdRef;
}

void VmImportActionBase::attachCdDrive(const QString& vmRef)
{
    XenAPI::Session* session = this->GetSession();
    const QVariantList allowed = XenAPI::VM::get_allowed_VBD_devices(session, vmRef).toList();

    QVariantMap vbdRecord;
    vbdRecord["VM"]           = vmRef;
    vbdRecord["VDI"]          = QString(XENOBJECT_NULL);
    vbdRecord["userdevice"]   = allowed.isEmpty() || allowed.contains("3") ? QString("3") : allowed.first().toString();
    vbdRecord["bootable"]     = false;
    vbdRecord["mode"]         = QString("RO");
    vbdRecord["type"]         = QString("CD");
    vbdRecord["empty"]        = true;
    vbdRecord["other_config"] = QVariantMap();
    vbdRecord["qos_algorithm_type"]   = QString("");
    vbdRecord["qos_algorithm_params"] = QVariantMap();
    XenAPI::VBD::create(session, vbdRecord);
}

// ─── createVif ───────────────────────────────────────────────────────────────

void VmImportActionBase::createVif(const QString& vmRef,
                                   const QString& networkRef,
                                   int deviceIndex,
                                   const QString& mac)
{
    XenAPI::Session* session = this->GetSession();

    QVariantMap vifRecord;
    vifRecord["device"]       = QString::number(deviceIndex);
    vifRecord["network"]      = networkRef;
    vifRecord["VM"]           = vmRef;
    vifRecord["MAC"]          = mac;
    vifRecord["MTU"]          = 1500;
    vifRecord["other_config"] = QVariantMap();
    vifRecord["locking_mode"] = QString("network_default");
    // The server refuses a record without these
    vifRecord["qos_algorithm_type"]   = QString("");
    vifRecord["qos_algorithm_params"] = QVariantMap();

    const QString vifRef = XenAPI::VIF::create(session, vifRecord);
    qDebug() << "VmImportActionBase: created VIF" << vifRef;
}

// ─── cleanupVm ───────────────────────────────────────────────────────────────

void VmImportActionBase::cleanupVm(const QString& vmRef)
{
    if (vmRef.isEmpty())
        return;

    XenAPI::Session* session = this->GetSession();
    if (!session)
        return;

    qDebug() << "VmImportActionBase: cleaning up partial VM" << vmRef;
    try
    {
        XenAPI::VM::destroy(session, vmRef);
    }
    catch (const std::exception& e)
    {
        qWarning() << "VmImportActionBase: cleanup destroy failed:" << e.what();
    }

    const QStringList disks = this->m_uploadedVdiRefs;
    for (const QString& vdiRef : disks)
        this->destroyDisk(vdiRef);
}

// ─── destroyDisk ─────────────────────────────────────────────────────────────

void VmImportActionBase::destroyDisk(const QString& vdiRef)
{
    this->m_uploadedVdiRefs.removeAll(vdiRef);

    // After an interrupted upload the server needs a moment to let go of the disk
    for (int attempt = 1; ; ++attempt)
    {
        try
        {
            XenAPI::VDI::destroy(this->GetSession(), vdiRef);
            return;
        } catch (const std::exception& e)
        {
            const Failure* failure = dynamic_cast<const Failure*>(&e);
            const QString code = failure ? failure->errorDescription().value(0) : QString();
            if (attempt == 20 || (code != "VDI_IN_USE" && code != "OTHER_OPERATION_IN_PROGRESS"))
            {
                qWarning() << "VmImportActionBase: failed to destroy disk" << vdiRef << ":" << e.what();
                return;
            }
        }
        QThread::msleep(500);
    }
}

// ─── applyFixups ─────────────────────────────────────────────────────────────

bool VmImportActionBase::applyFixups(const QString& vmRef, const QString& fixupIsoSrRef)
{
    if (fixupIsoSrRef.isEmpty())
    {
        qWarning() << "VmImportActionBase::applyFixups: no fixup ISO SR specified";
        return false;
    }

    XenAPI::Session* session = this->GetSession();

    // ── Step 1: Find the fixup ISO VDI on the selected SR ─────────────────
    QVariantList vdiRefs;
    try
    {
        QVariantMap srRecord = XenAPI::SR::get_record(session, fixupIsoSrRef);
        QVariant vdiField = srRecord.value("VDIs");
        if (vdiField.canConvert<QVariantList>())
            vdiRefs = vdiField.toList();
    }
    catch (const std::exception& e)
    {
        qWarning() << "VmImportActionBase::applyFixups: failed to read SR record:" << e.what();
        return false;
    }

    QString fixupVdiRef;
    for (const QVariant& v : vdiRefs)
    {
        const QString ref = v.toString();
        if (ref.isEmpty())
            continue;
        try
        {
            const QString name = XenAPI::VDI::get_name_label(session, ref);
            if (name.contains("linuxfixup", Qt::CaseInsensitive) ||
                name.contains("xenserver-linuxfixup", Qt::CaseInsensitive))
            {
                fixupVdiRef = ref;
                break;
            }
        }
        catch (const std::exception&)
        {
            // VDI may have been deleted between list and get — skip
        }
    }

    if (fixupVdiRef.isEmpty())
    {
        qWarning() << "VmImportActionBase::applyFixups: fixup ISO not found on SR"
                   << fixupIsoSrRef
                   << "— ensure 'xenserver-linuxfixup-disk.iso' is uploaded to that SR";
        return false;
    }

    // ── Step 2: Attach it as a read-only CDROM ────────────────────────────
    QVariant allowedDevices = XenAPI::VM::get_allowed_VBD_devices(session, vmRef);
    QString cdDevice = "3";
    if (allowedDevices.canConvert<QVariantList>())
    {
        const QVariantList devices = allowedDevices.toList();
        if (!devices.isEmpty())
            cdDevice = devices.first().toString();
    }

    try
    {
        QVariantMap vbdRecord;
        vbdRecord["VM"]           = vmRef;
        vbdRecord["VDI"]          = fixupVdiRef;
        vbdRecord["userdevice"]   = cdDevice;
        vbdRecord["bootable"]     = false;
        vbdRecord["mode"]         = QString("RO");
        vbdRecord["type"]         = QString("CD");
        vbdRecord["empty"]        = false;
        vbdRecord["other_config"] = QVariantMap();
        vbdRecord["qos_algorithm_type"]   = QString("");
        vbdRecord["qos_algorithm_params"] = QVariantMap();

        XenAPI::VBD::create(session, vbdRecord);
        qDebug() << "VmImportActionBase::applyFixups: attached fixup ISO VDI" << fixupVdiRef;
    }
    catch (const std::exception& e)
    {
        qWarning() << "VmImportActionBase::applyFixups: VBD create failed:" << e.what();
        return false;
    }

    // ── Step 3: Prepend "d" to the HVM boot order ────────────────────────
    try
    {
        QVariantMap bootParams = XenAPI::VM::get_HVM_boot_params(session, vmRef);
        const QString oldOrder = bootParams.value("order", "dc").toString();
        const QString newOrder = oldOrder.startsWith('d') ? oldOrder : ("d" + oldOrder);
        bootParams["order"] = newOrder;
        XenAPI::VM::set_HVM_boot_params(session, vmRef, bootParams);
        qDebug() << "VmImportActionBase::applyFixups: boot order set to" << newOrder;
    }
    catch (const std::exception& e)
    {
        qWarning() << "VmImportActionBase::applyFixups: failed to update boot order:" << e.what();
    }

    return true;
}
