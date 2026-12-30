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

#include "importapplianceaction.h"
#include "../../../utils/gzfile.h"
#include "../../../ovf/ovfpackage.h"
#include "../../xenapi/xenapi_VM.h"
#include "../../xenapi/xenapi_Task.h"
#include "../../xenapi/vm_appliance.h"
#include "../../session.h"
#include "../../network/connection.h"
#include "../../failure.h"
#include <memory>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QTemporaryDir>
#include <QDebug>

// ─── Local helpers ───────────────────────────────────────────────────────────

// Parse a semicolon-separated "key=value;key2=value2" string into a QVariantMap.
// Matches the inverse of the export serialisation in ExportApplianceAction::buildVirtualSystem().
static QVariantMap parseSemicolonKvMap(const QString& s)
{
    QVariantMap result;
    const QStringList parts = s.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString& part : parts)
    {
        const int eq = part.indexOf(QLatin1Char('='));
        if (eq > 0)
            result.insert(part.left(eq).trimmed(), part.mid(eq + 1).trimmed());
    }
    return result;
}

// ─── Constructor ─────────────────────────────────────────────────────────────

ImportApplianceAction::ImportApplianceAction(XenConnection* connection,
                                             const QString& ovfFilePath,
                                             const QList<OvfVmMapping>& vmMappings,
                                             bool verifyManifest,
                                             bool verifySignature,
                                             bool runFixups,
                                             const QString& fixupIsoSrRef,
                                             bool startAutomatically,
                                             QObject* parent)
    : VmImportActionBase(connection, "Import Appliance", "Importing OVF/OVA appliance...", parent)
    , m_vmMappings(vmMappings)
    , m_verifyManifest(verifyManifest)
    , m_verifySignature(verifySignature)
    , m_runFixups(runFixups)
    , m_fixupIsoSrRef(fixupIsoSrRef)
    , m_startAutomatically(startAutomatically)
{
    this->SetSafeToExit(false);
    this->SetCanCancel(true);
    this->m_sourcePath = ovfFilePath;

    // RBAC checks matching C# ApplianceAction
    this->AddApiMethodToRoleCheck("VM.create");
    this->AddApiMethodToRoleCheck("VM.destroy");
    this->AddApiMethodToRoleCheck("VM.hard_shutdown");
    this->AddApiMethodToRoleCheck("VM.start");
    this->AddApiMethodToRoleCheck("VM.add_to_other_config");
    this->AddApiMethodToRoleCheck("VM.remove_from_other_config");
    this->AddApiMethodToRoleCheck("VM.set_HVM_boot_params");
    this->AddApiMethodToRoleCheck("VDI.create");
    this->AddApiMethodToRoleCheck("VDI.destroy");
    this->AddApiMethodToRoleCheck("VBD.create");
    this->AddApiMethodToRoleCheck("VIF.create");
}

// ─── onCancel ────────────────────────────────────────────────────────────────

void ImportApplianceAction::onCancel()
{
    // Cancel any in-flight XenAPI task (upload task registered via SetRelatedTaskRef)
    this->cancelRelatedTask();
}

// ─── Run ─────────────────────────────────────────────────────────────────────

void ImportApplianceAction::run()
{
    XenAPI::Session* session = this->GetSession();
    if (!session)
    {
        this->setError("No active session");
        this->setState(Failed);
        return;
    }

    try
    {
        // ── Step 0: OVA extraction (if the source is a .ova TAR archive) ────
        // The action receives the original file path. For .ova files, all disk
        // files are inside a TAR archive that must be extracted to a temp
        // directory before we can upload them.  The temp dir is auto-deleted
        // when it goes out of scope at the end of run().
        // C# equivalent: ImportApplianceAction.RunCore() → m_package.ExtractToWorkingDir()
        QTemporaryDir workingDir;
        QString effectiveOvfPath = this->m_sourcePath;

        if (this->m_sourcePath.toLower().endsWith(".ova"))
        {
            if (!workingDir.isValid())
            {
                this->setError("Failed to create temporary directory for OVA extraction.");
                this->setState(Failed);
                return;
            }

            this->SetDescription("Extracting OVA archive...");
            this->SetPercentComplete(2);
            this->checkCancelled();

            QString extractErr;
            const bool ok = OvfPackage::ExtractAllToDir(
                this->m_sourcePath,
                workingDir.path(),
                extractErr,
                [this]() { return this->IsCancelRequested(); });

            if (!ok)
            {
                this->checkCancelled();
                this->setError(QString("OVA extraction failed: %1").arg(extractErr));
                this->setState(Failed);
                return;
            }

            // Find the .ovf descriptor among the extracted files
            QDir dir(workingDir.path());
            const QStringList ovfFiles = dir.entryList(QStringList() << "*.ovf", QDir::Files);
            if (ovfFiles.isEmpty())
            {
                this->setError("No .ovf descriptor found in extracted OVA archive.");
                this->setState(Failed);
                return;
            }
            effectiveOvfPath = dir.filePath(ovfFiles.first());
            qDebug() << "ImportApplianceAction: OVA extracted to" << workingDir.path()
                     << "OVF:" << effectiveOvfPath;
        }

        // ── Step 1: Parse OVF package ─────────────────────────────────────
        this->SetDescription("Parsing OVF package...");
        this->SetPercentComplete(5);
        this->checkCancelled();

        OvfPackage pkg(effectiveOvfPath);
        if (!pkg.IsValid())
        {
            this->setError(QString("Failed to parse OVF package: %1").arg(pkg.ParseError()));
            this->setState(Failed);
            return;
        }
        if (pkg.HasEncryption())
        {
            this->setError("Encrypted OVF packages are not supported.");
            this->setState(Failed);
            return;
        }

        // ── Step 2: Manifest / signature verification ─────────────────────
        if (this->m_verifySignature && !pkg.HasSignature())
        {
            this->setError("Signature verification was requested but no .cert file was found.");
            this->setState(Failed);
            return;
        }
        if ((this->m_verifyManifest || this->m_verifySignature) && !pkg.HasManifest())
        {
            this->setError("Manifest verification was requested but no .mf file was found.");
            this->setState(Failed);
            return;
        }
        if (this->m_verifyManifest)
        {
            this->SetDescription("Verifying manifest...");
            this->checkCancelled();

            const QString workingDir = QFileInfo(effectiveOvfPath).absolutePath();
            const QString baseName   = QFileInfo(effectiveOvfPath).completeBaseName();
            QString verifyErr;
            const bool ok = OvfPackage::VerifyManifest(
                workingDir, baseName, verifyErr,
                [this]() { return this->IsCancelRequested(); });

            this->checkCancelled();

            if (!ok)
            {
                this->setError(QString("Manifest verification failed: %1").arg(verifyErr));
                this->setState(Failed);
                return;
            }
            qDebug() << "ImportApplianceAction: manifest verified OK";
        }
        // Signature verification (certificate-based) is not yet implemented.
        if (this->m_verifySignature)
            qWarning() << "ImportApplianceAction: certificate signature verification not yet implemented";

        this->SetPercentComplete(10);
        this->checkCancelled();

        // ── Step 3: Create VM_appliance if multi-VM ───────────────────────
        this->SetDescription("Preparing import...");
        const bool isMultiVm = (this->m_vmMappings.size() > 1) || !pkg.PackageName().isEmpty();
        if (isMultiVm && !pkg.PackageName().isEmpty())
        {
            this->SetDescription(QString("Creating appliance '%1'...").arg(pkg.PackageName()));
            QVariantMap appRecord;
            appRecord["name_label"]       = pkg.PackageName();
            appRecord["name_description"] = QString("Imported from %1").arg(
                                                QFileInfo(this->m_sourcePath).fileName());
            try
            {
                this->m_applianceRef = XenAPI::VM_appliance::create(session, appRecord);
                qDebug() << "ImportApplianceAction: created VM_appliance" << this->m_applianceRef;
            }
            catch (const Failure& f)
            {
                qWarning() << "ImportApplianceAction: VM_appliance.create failed:" << f.what()
                           << "— continuing without appliance grouping";
                this->m_applianceRef.clear();
            }
        }

        this->SetPercentComplete(15);

        // ── Step 4: Per-VM import loop ────────────────────────────────────
        const int vmCount = this->m_vmMappings.size();
        for (int vmIdx = 0; vmIdx < vmCount; ++vmIdx)
        {
            this->checkCancelled();

            const OvfVmMapping& mapping = this->m_vmMappings.at(vmIdx);
            const int vmProgressBase = 15 + (vmIdx * 80 / vmCount);
            const int vmProgressEnd  = 15 + ((vmIdx + 1) * 80 / vmCount);

            const QString systemId = mapping.virtualSystemId;
            const QString vmName = pkg.VirtualSystemNames().value(pkg.VirtualSystemIds().indexOf(systemId),
                                                                  systemId.isEmpty() ? pkg.PackageName() : systemId);
            this->SetDescription(QString("Importing VM '%1'...").arg(vmName));
            this->SetPercentComplete(vmProgressBase);
            qDebug() << "ImportApplianceAction: importing VM" << vmName;

            // ── 4a: Build and submit VM.create record ─────────────────────
            // Use RASD virtual hardware if available; fall back to safe defaults.
            const QMap<QString, OvfVirtualHardware> hwMap = pkg.VirtualHardwareBySystem();
            const OvfVirtualHardware hw = hwMap.value(systemId); // empty struct if not found

            const int    vcpus    = (hw.vcpuCount  > 0) ? hw.vcpuCount  : 1;
            const qint64 memMax   = (hw.memoryBytes > 0) ? hw.memoryBytes
                                                          : static_cast<qint64>(512 * 1024 * 1024);
            // Enforce minimum 64 MB; dynamic_min = 25 % of max (matches C# defaults)
            const qint64 memMin   = qMin(memMax, qMax(static_cast<qint64>(64 * 1024 * 1024), memMax / 4));

            QVariantMap vmRecord;
            vmRecord["name_label"]             = vmName;
            vmRecord["name_description"]       = QString("Imported from %1").arg(
                                                       QFileInfo(this->m_sourcePath).fileName());
            vmRecord["memory_static_max"]      = memMax;
            vmRecord["memory_static_min"]      = memMin;
            vmRecord["memory_dynamic_max"]     = memMax;
            vmRecord["memory_dynamic_min"]     = memMin;
            vmRecord["VCPUs_max"]              = vcpus;
            vmRecord["VCPUs_at_startup"]       = vcpus;
            const OvfStartup startup = pkg.StartupBySystem().value(systemId);
            vmRecord["order"]                  = startup.order;
            vmRecord["start_delay"]            = startup.startDelay;
            vmRecord["shutdown_delay"]         = startup.stopDelay;
            vmRecord["actions_after_shutdown"] = QString("destroy");
            vmRecord["actions_after_reboot"]   = QString("restart");
            vmRecord["actions_after_crash"]    = QString("restart");

            // ── Boot / platform from OVF xen config (or safe defaults) ───
            // Prefer values exported by OvfWriter (xen:Data elements) or C# XenAdmin
            // (VirtualSystemOtherConfigurationData). Fall back to HVM BIOS defaults only
            // when no xen config is present (e.g. third-party OVF tools).
            const QMap<QString, QString> xenCfg = pkg.XenConfigBySystem().value(systemId);

            const bool hasPvConfig = xenCfg.contains("PV_bootloader")
                                  || xenCfg.contains("PV_kernel");

            if (xenCfg.contains("HVM_boot_policy"))
            {
                vmRecord["HVM_boot_policy"] = xenCfg.value("HVM_boot_policy");
            }
            else if (!hasPvConfig)
            {
                // No PV configuration present → assume HVM with BIOS order
                vmRecord["HVM_boot_policy"] = QString("BIOS order");
            }
            // else: PV VM — leave HVM_boot_policy absent

            if (xenCfg.contains("HVM_boot_params"))
            {
                vmRecord["HVM_boot_params"] = parseSemicolonKvMap(xenCfg.value("HVM_boot_params"));
            }
            else if (!hasPvConfig)
            {
                QVariantMap bootParams;
                bootParams["order"] = "dc";
                vmRecord["HVM_boot_params"] = bootParams;
            }

            if (xenCfg.contains("platform"))
            {
                vmRecord["platform"] = parseSemicolonKvMap(xenCfg.value("platform"));
            }
            else
            {
                QVariantMap platform;
                platform["nx"]     = "true";
                platform["acpi"]   = "1";
                platform["apic"]   = "true";
                platform["pae"]    = "true";
                platform["stdvga"] = "false";
                vmRecord["platform"] = platform;
            }

            if (xenCfg.contains("PV_bootloader"))
                vmRecord["PV_bootloader"] = xenCfg.value("PV_bootloader");
            if (xenCfg.contains("PV_kernel"))
                vmRecord["PV_kernel"] = xenCfg.value("PV_kernel");
            if (xenCfg.contains("PV_ramdisk"))
                vmRecord["PV_ramdisk"] = xenCfg.value("PV_ramdisk");
            if (xenCfg.contains("PV_args"))
                vmRecord["PV_args"] = xenCfg.value("PV_args");
            if (xenCfg.contains("PV_bootloader_args"))
                vmRecord["PV_bootloader_args"] = xenCfg.value("PV_bootloader_args");
            // C# Import.CreateVm: the VM has to be created hidden; it is made visible
            // at the end, after all the setup is done (step 4e)
            vmRecord["other_config"] = QVariantMap{{"HideFromXenCenter", "true"}};
            if (!this->m_applianceRef.isEmpty())
                vmRecord["appliance"] = this->m_applianceRef;
            if (!mapping.targetHostRef.isEmpty())
                vmRecord["affinity"] = mapping.targetHostRef;

            QString vmRef;
            this->SetDescription(QString("Creating VM record for '%1'...").arg(vmName));
            this->step(tr("Failed to create VM '%1'").arg(vmName), [&]() { vmRef = this->createVm(vmRecord, this->m_applianceRef); });

            this->m_createdVmRefs << vmRef;
            if (this->m_importedVmRef.isEmpty())
                this->m_importedVmRef = vmRef;

            // C# Import: on any failure while setting up this VM, destroy it and rethrow
            try
            {
                // ── 4b: Upload disks ──────────────────────────────────────────
                const int diskCount = mapping.diskMappings.size();
                for (int diskIdx = 0; diskIdx < diskCount; ++diskIdx)
                {
                    this->checkCancelled();

                    const OvfDiskMapping& dm = mapping.diskMappings.at(diskIdx);

                    // Resolve SR: per-disk mapping → default SR in mapping → pool default
                    QString srRef = dm.targetSrRef;
                    if (srRef.isEmpty())
                        srRef = mapping.defaultSrRef;
                    if (srRef.isEmpty())
                        throw std::runtime_error(tr("No storage was chosen for the disk '%1'.").arg(dm.diskHref).toStdString());

                    // Build local disk file path.
                    // For .ovf (folder-based), disks are alongside the .ovf.
                    // For .ova, effectiveOvfPath points to the extracted .ovf in a temp dir
                    // and all disk files were extracted to that same dir.
                    QFileInfo ovfFi(effectiveOvfPath);
                    const QString diskPath = ovfFi.absoluteDir().filePath(dm.diskHref);
                    if (!QFile::exists(diskPath))
                        throw std::runtime_error(tr("Disk file not found: %1").arg(diskPath).toStdString());

                    const int diskProgressStart = vmProgressBase + (diskIdx * (vmProgressEnd - vmProgressBase) / qMax(diskCount, 1));
                    const int diskProgressEnd   = vmProgressBase + ((diskIdx + 1) * (vmProgressEnd - vmProgressBase) / qMax(diskCount, 1));

                    // The server only takes the disk itself (C# Import.ImportFile)
                    QString uploadPath = diskPath;
                    std::unique_ptr<QTemporaryDir> unpacked; // Removed after the upload
                    const QString compression = pkg.FileCompression(dm.diskHref);
                    if (compression == "gzip")
                    {
                        this->SetDescription(QString("Decompressing disk '%1' (%2/%3)...")
                                                 .arg(dm.diskHref).arg(diskIdx + 1).arg(diskCount));
                        unpacked.reset(new QTemporaryDir());
                        if (!unpacked->isValid())
                            throw std::runtime_error(unpacked->errorString().toStdString());
                        uploadPath = unpacked->filePath("disk.vhd");
                        QString unpackError;
                        const bool ok = GzFile::Decompress(diskPath, uploadPath, [this](int) { return !this->IsCancelRequested(); }, unpackError);
                        this->checkCancelled();
                        if (!ok)
                            throw std::runtime_error(tr("Failed to decompress disk '%1': %2").arg(dm.diskHref, unpackError).toStdString());
                    } else if (!compression.isEmpty())
                    {
                        throw std::runtime_error(tr("Disk '%1' is compressed in an unknown way (%2).").arg(dm.diskHref, compression).toStdString());
                    }

                    this->SetDescription(QString("Uploading disk '%1' (%2/%3)...")
                                             .arg(dm.diskHref).arg(diskIdx + 1).arg(diskCount));
                    this->SetPercentComplete(diskProgressStart);

                    QString vdiRef;
                    this->step(tr("Failed to upload disk '%1'").arg(dm.diskHref), [&]()
                    {
                        vdiRef = this->uploadDisk(srRef, dm.diskHref, uploadPath, 0, diskProgressStart, diskProgressEnd);
                    });

                    // Attach as VBD (first disk is bootable)
                    this->SetDescription(QString("Attaching disk '%1' (%2/%3)...")
                                             .arg(dm.diskHref).arg(diskIdx + 1).arg(diskCount));
                    this->step(tr("Failed to attach disk '%1'").arg(dm.diskHref),
                               [&]() { this->attachDisk(vmRef, vdiRef, (diskIdx == 0), "RW", "Disk"); });
                }

                // ── 4c: Create VIFs ───────────────────────────────────────────
                for (int vifIdx = 0; vifIdx < mapping.networkMappings.size(); ++vifIdx)
                {
                    this->checkCancelled();

                    const OvfNetworkMapping& nm = mapping.networkMappings.at(vifIdx);
                    if (nm.targetNetworkRef.isEmpty())
                        continue;

                    this->SetDescription(QString("Creating network interface %1/%2 for '%3'...")
                                             .arg(vifIdx + 1)
                                             .arg(mapping.networkMappings.size())
                                             .arg(vmName));
                    this->step(tr("Failed to create a network interface for '%1'").arg(vmName),
                               [&]() { this->createVif(vmRef, nm.targetNetworkRef, vifIdx, nm.mac); });
                }

                // ── 4d: OS fixups (optional) ──────────────────────────────────
                // C# equivalent: OVF.SetRunOnceBootCDROMOSFixup / SetTargetISOSRInRASD
                // Attach fixup ISO from the selected SR as a CDROM and boot from it first.
                bool hasCdDrive = false;
                if (this->m_runFixups)
                {
                    this->checkCancelled();
                    this->SetDescription(QString("Applying OS fixups for '%1'...").arg(vmName));
                    hasCdDrive = this->applyFixups(vmRef, this->m_fixupIsoSrRef);
                    if (!hasCdDrive)
                        qWarning() << "ImportApplianceAction: fixups requested but could not be applied for VM" << vmRef;
                }

                if (hw.hasCdDrive && !hasCdDrive)
                    this->step(tr("Failed to create the CD drive of '%1'").arg(vmName), [&]() { this->attachCdDrive(vmRef); });

                // ── 4e: Make the VM visible now that it is fully set up ─────────
                XenAPI::VM::remove_from_other_config(session, vmRef, "HideFromXenCenter");
            }
            catch (...)
            {
                qWarning() << "ImportApplianceAction: import interrupted, destroying VM" << vmRef;
                this->cleanupVm(vmRef);
                throw;
            }

            this->SetPercentComplete(vmProgressEnd);
        }

        this->SetDescription("Finalizing import...");

        // ── Step 5: Auto-start ────────────────────────────────────────────
        if (this->m_startAutomatically)
        {
            this->SetDescription("Starting virtual machine(s)...");
            this->SetPercentComplete(95);
            this->checkCancelled();

            // What was imported is kept, even if it can't be started
            this->step(tr("The import is complete, but the virtual machines could not be started"), [&]()
            {
                if (!this->m_applianceRef.isEmpty())
                {
                    this->pollToCompletion(XenAPI::VM_appliance::async_start(session, this->m_applianceRef, false), 95, 100);
                    return;
                }
                for (const QString& vmRef : this->m_createdVmRefs)
                    this->pollToCompletion(XenAPI::VM::async_start(session, vmRef, false, false), 95, 100);
            });
        }

        this->SetPercentComplete(100);
        this->SetDescription("Import complete.");
        this->setState(Completed);
    }
    catch (const CancelledException&)
    {
        this->SetDescription("Import cancelled.");
        this->setState(Cancelled);
    }
    catch (const Failure& f)
    {
        this->setError(f.message(), f.errorDescription());
        this->setState(Failed);
    }
    catch (const std::exception& e)
    {
        this->setError(QString::fromUtf8(e.what()));
        this->setState(Failed);
    }
}

// ─── QList<QVariantMap> parseVirtualSystems / buildVmRecord
// (implementations moved to importapplianceaction_vs.cpp if needed, or inlined below)

