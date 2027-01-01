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

// C# equivalents: xenadmin/XenModel/Actions/DR

#ifndef DRACTIONS_H
#define DRACTIONS_H

#include "../../asyncoperation.h"
#include "../vm/vmstartabstractaction.h"
#include "drdatabase.h"

//! An SR found on a device (C# SR.SRInfo)
struct XENLIB_EXPORT DrSrInfo
{
    QString uuid;
    QString name;
    QString description;
    bool hasMetadata = false; //!< There is the configuration of a pool on it
};

//! A device with mirrored SRs (C# ScannedDeviceInfo)
struct XENLIB_EXPORT DrDevice
{
    QString srType;
    QVariantMap deviceConfig;
    QList<DrSrInfo> srs;
};

//! Finds the SRs on which the pool can keep its configuration, or on which another pool can have kept it
class XENLIB_EXPORT DrGetSupportedSrsAction : public AsyncOperation
{
    public:
        explicit DrGetSupportedSrsAction(XenConnection* connection, QObject* parent = nullptr);

        QStringList GetSrRefs() const { return this->m_srRefs; }

    protected:
        void run() override;

    private:
        QStringList m_srRefs;
};

//! Looks for SRs that the pool doesn't have yet, on an iSCSI device or on all devices of the host bus adapters
class XENLIB_EXPORT DrFindSrsAction : public AsyncOperation
{
    public:
        //! For "lvmoiscsi" with a device config, for "lvmohba" without
        DrFindSrsAction(XenConnection* connection, const QString& srType, const QVariantMap& deviceConfig = QVariantMap(), QObject* parent = nullptr);

        //! Only devices with SRs
        QList<DrDevice> GetDevices() const { return this->m_devices; }

    protected:
        void run() override;

    private:
        QStringList getHbaScsiIds(const QString& coordinatorRef);

        const QString m_srType;
        const QVariantMap m_deviceConfig;
        QList<DrDevice> m_devices;
};

//! Attaches the given SRs of a device. This makes a DR_task, which is to be removed in the end with DrTaskDestroyAction
class XENLIB_EXPORT DrTaskCreateAction : public AsyncOperation
{
    public:
        DrTaskCreateAction(XenConnection* connection, const DrDevice& device, QObject* parent = nullptr);

        //! Empty if there is nothing to remove
        QString GetTaskRef() const { return this->m_taskRef; }
        QStringList GetIntroducedSrRefs() const { return this->m_srRefs; }

    protected:
        void run() override;

    private:
        const DrDevice m_device;
        QString m_taskRef;
        QStringList m_srRefs;
};

//! Ends a DR_task. The server detaches the SRs that it attached and that no recovered VM uses
class XENLIB_EXPORT DrTaskDestroyAction : public AsyncOperation
{
    public:
        DrTaskDestroyAction(XenConnection* connection, const QString& taskRef, const QString& srNames, QObject* parent = nullptr);

    protected:
        void run() override;

    private:
        const QString m_taskRef;
};

//! Reads the pool configurations that are on the SRs (C# GetMetadataVDIsAction and VdiLoadMetadataAction)
class XENLIB_EXPORT DrLoadMetadataAction : public AsyncOperation
{
    public:
        DrLoadMetadataAction(XenConnection* connection, const QStringList& srUuids, QObject* parent = nullptr);

        //! Only pools that have VMs or vApps
        QList<DrPoolMetadata> GetPools() const { return this->m_pools; }
        //! Which configurations could not be read, and why
        QStringList GetErrors() const { return this->m_errors; }

    protected:
        void run() override;

    private:
        const QStringList m_srUuids;
        QList<DrPoolMetadata> m_pools;
        QStringList m_errors;
};

//! Recovers the selected vApps and VMs of a pool. Goes on with the others if one fails
class XENLIB_EXPORT DrRecoverAction : public AsyncOperation
{
    Q_OBJECT

    public:
        DrRecoverAction(XenConnection* connection, const DrPoolMetadata& selection, QObject* parent = nullptr);

    signals:
        void ObjectStarted(const QString& ref);
        //! The error is empty if it was recovered
        void ObjectFinished(const QString& ref, const QString& error);

    protected:
        void run() override;

    private:
        const DrPoolMetadata m_selection;
};

//! Starts what was recovered. Goes on with the others if one fails
class XENLIB_EXPORT DrStartAction : public AsyncOperation
{
    public:
        DrStartAction(XenConnection* connection,
                      const QStringList& vmUuids,
                      const QStringList& applianceUuids,
                      bool paused,
                      VMStartAbstractAction::WarningDialogHAInvalidConfig warningDialogHAInvalidConfig,
                      VMStartAbstractAction::StartDiagnosisForm startDiagnosisForm,
                      QObject* parent = nullptr);

    protected:
        void run() override;

    private:
        void startVm(const QString& uuid);
        void startAppliance(const QString& uuid);

        const QStringList m_vmUuids;
        const QStringList m_applianceUuids;
        const bool m_paused;
        VMStartAbstractAction::WarningDialogHAInvalidConfig m_warningDialogHAInvalidConfig;
        VMStartAbstractAction::StartDiagnosisForm m_startDiagnosisForm;
};

/*!
 * \brief Shuts down and deletes VMs and vApps, but none of their disks
 *
 * After a test failover, the disks are on the copy of the storage. Before a recovery, the VM that is deleted has the
 * same disks as the one that is recovered. For the same reason, the image of a suspended VM is kept, too.
 */
class XENLIB_EXPORT DrDestroyVmsAction : public AsyncOperation
{
    public:
        DrDestroyVmsAction(XenConnection* connection, const QStringList& vmUuids, const QStringList& applianceUuids, QObject* parent = nullptr);

    protected:
        void run() override;

    private:
        void destroyVm(const QString& ref);

        const QStringList m_vmUuids;
        const QStringList m_applianceUuids;
};

/*!
 * \brief Detaches and forgets SRs after a test failover. Those that are gone already are fine
 *
 * C# only asks the server to forget them, which it refuses as long as they are attached, and C# doesn't tell.
 */
class XENLIB_EXPORT DrForgetSrsAction : public AsyncOperation
{
    public:
        DrForgetSrsAction(XenConnection* connection, const QStringList& srRefs, QObject* parent = nullptr);

    protected:
        void run() override;

    private:
        void forgetSr(const QString& ref);

        const QStringList m_srRefs;
};

#endif // DRACTIONS_H
