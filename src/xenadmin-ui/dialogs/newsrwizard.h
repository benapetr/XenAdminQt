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

#ifndef NEWSRWIZARD_H
#define NEWSRWIZARD_H

#include <QWizard>
#include <QButtonGroup>
#include <QList>
#include <QMap>
#include <QSharedPointer>
#include <QVariantMap>
#include "xenlib/xen/actions/sr/iscsipopulateactions.h"

class MainWindow;
class WizardNavigationPane;
class XenConnection;
class SR;
class Host;
class AsyncOperation;
class QGroupBox;
class QRadioButton;

namespace Ui
{
    class NewSRWizard;
}

// Storage Repository Types
enum class SRType
{
    NFS,
    iSCSI,
    LocalStorage,
    CIFS,
    HBA,
    FCoE,
    NFS_ISO,
    CIFS_ISO
};

class NewSRWizard : public QWizard
{
    Q_OBJECT

    public:
        struct FibreChannelDevice
        {
            QString scsiId;
            QString vendor;
            QString serial;
            QString path;
            qint64 size;
            QString adapter;
            QString channel;
            QString id;
            QString lun;
            QString nameLabel;
            QString nameDescription;
            QString eth;
            bool poolMetadataDetected;
            QString existingSrUuid;
            QVariantMap existingSrConfiguration;
            QString srType; //!< Of the SR to create or to reattach
            QString srName;
        };

        explicit NewSRWizard(XenConnection* connection, MainWindow* parent = nullptr);
        explicit NewSRWizard(XenConnection* connection, const QSharedPointer<SR>& srToReattach, MainWindow* parent = nullptr);
        ~NewSRWizard() override;

        enum PageIds
        {
            Page_Rbac, // Only if the user has a role
            Page_Type,
            Page_NameDescription,
            Page_Configuration,
            Page_Summary
        };

        SRType GetSelectedSRType() const
        {
            return this->m_selectedSRType;
        }
        QString GetSRName() const
        {
            return this->m_srName;
        }
        QString GetSRDescription() const
        {
            return this->m_srDescription;
        }

        void SetInitialSrType(SRType srType, bool lockTypes);

        //! The types to choose from when this SR is attached again. Empty if the wizard can't do that
        static QList<SRType> GetReattachTypes(const QSharedPointer<SR>& sr);

        QString GetServer() const
        {
            return this->m_server;
        }
        QString GetServerPath() const
        {
            return this->m_serverPath;
        }
        QString GetUsername() const
        {
            return this->m_username;
        }
        QString GetPassword() const
        {
            return this->m_password;
        }
        int GetPort() const
        {
            return this->m_port;
        }
        QString GetLocalPath() const
        {
            return this->m_localPath;
        }
        QString GetLocalFilesystem() const
        {
            return this->m_localFilesystem;
        }

    public slots:
        void accept() override;

    protected:
        bool validateCurrentPage() override;

    private slots:
        void onSRTypeChanged();
        void onNameTextChanged();
        void onConfigurationChanged();
        void onTestConnection();
        void onCreateNewSRToggled(bool checked);
        void onExistingSRSelected();
        void resetNetworkScan();
        void onIscsiTargetChanged();
        void onScanISCSITarget();
        void onISCSIIqnSelected(int index);
        void onISCSILunSelected(int index);
        void onScanFibreDevices();
        void onFibreDeviceSelectionChanged();
        void onSelectAllFibreDevices();
        void onClearAllFibreDevices();
        void onChapToggled(bool checked);
        void onPageChanged(int pageId);

    private:
        enum class ActionMode
        {
            Create,
            Introduce,
            Reattach
        };

        struct PlannedAction
        {
            ActionMode mode = ActionMode::Create;
            QSharedPointer<Host> host; //!< The coordinator, except for local storage
            QSharedPointer<SR> srToReattach;
            QString srUuid;
            QString srName;
            QString srDescription;
            QString srType;
            QString contentType;
            QVariantMap deviceConfig;
            QVariantMap smConfig;
        };

        enum class ExistingSrDecision
        {
            Cancel,
            Reattach,
            Format
        };

        void setupPages();
        void setupRbacPage(bool reattach);
        void setupNavigationPane();
        void initializeTypePage();
        void initializeNamePage();
        void initializeConfigurationPage();
        void initializeSummaryPage();
        void updateConfigurationSection();
        void updateNavigationSelection();
        void generateDefaultName();
        void nameFibreDevices();
        void updateSummary();
        bool validateTypePage() const;
        bool validateNamePage() const;
        bool warnIncomplete(const QString& message) const; //!< Says what is missing and returns false
        bool validateConfigurationPage() const;
        bool validateNetworkConfig() const;
        bool validateLocalConfig() const;
        bool validateISCSIConfig() const;
        bool validateFibreConfig() const;
        void collectNameAndDescription();
        void collectConfiguration();
        void resetISCSIState();
        //! What is typed as the target. Tells the user what is wrong with it and returns false
        bool readIscsiTarget(IscsiTarget& target);
        void scanIscsiLuns();
        void resetIscsiIqns(const QString& text);
        void resetIscsiLuns(const QString& text);
        //! nullptr if none is selected
        const IscsiIqnInfo* selectedIscsiIqn() const;
        const IscsiLunInfo* selectedIscsiLun() const;
        void resetFibreState();
        void updateNetworkReattachUI(bool enabled);
        void hideAllConfigurations();
        void applyReattachDefaults(const QSharedPointer<SR>& srToReattach);
        void setSrTypeSelection(SRType srType, bool lockTypes);
        QList<FibreChannelDevice> getSelectedFibreDevices() const;
        bool runProbeExtWithProgress(const QString& title, const QString& masterRef, const QVariantMap& deviceConfig, const QString& srType, QVariantList& probeResult, QString& errorMessage);
        bool runSrProbeWithProgress(const QString& title, const QString& masterRef, const QVariantMap& deviceConfig, const QString& srType, QVariantList& probeResult);
        QList<PlannedAction> buildPlannedActions(const QSharedPointer<Host>& host, QString& error) const;
        void fillLocalHosts();
        QSharedPointer<Host> selectedLocalHost() const;
        bool confirmAttach(const QList<PlannedAction>& plans);
        AsyncOperation* createActionFromPlan(const PlannedAction& plan) const;
        QString getExistingSRRefByUuid(const QString& srUuid) const;
        bool shouldUseIntroduce(const QString& srUuid) const;
        QString getLocalSrTypeString() const;
        QString getSelectedBlockSrType() const;
        QString getAlternativeBlockSrType(const QString& srType) const;
        //! Whether the servers have the storage driver for gfs2. XCP-ng doesn't
        bool isGfs2Available() const;
        bool isSrUuidInAnyConnectedPool(const QString& srUuid, XenConnection** outConnection = nullptr, QString* outName = nullptr) const;
        ExistingSrDecision askExistingSrDecision(const QString& title, const QString& details, bool foundExisting, bool allowFormat, bool showRepeatCheckbox, bool& repeatForRemaining) const;
        bool evaluateIscsiProbeDecision();
        bool evaluateFibreProbeDecision();
        //! False if it failed, which the user has been told
        bool probeForExistingSrs(const QVariantMap& deviceConfig, QString& usedSrType, QList<QVariantMap>& matches);
        //! The device config for a probe for that type of SR. gfs2 needs to know what the device is connected with
        QVariantMap getProbeConfig(const QVariantMap& deviceConfig, const QString& srType) const;
        static QVariantMap normalizeProbeConfig(const QVariantMap& config);
        void clearPlannedProbeSelections();
        QString getSelectedNfsVersion() const;

        QString getSRTypeString() const;
        QString getContentType() const;
        QVariantMap getDeviceConfig() const;
        QVariantMap getSMConfig() const;
        QString formatSRTypeString(SRType srType) const;

        XenConnection* m_connection;
        Ui::NewSRWizard* ui;
        WizardNavigationPane* m_navigationPane = nullptr;
        QButtonGroup* m_typeButtonGroup = nullptr;

        SRType m_selectedSRType = SRType::NFS;
        QString m_srName;
        QString m_srDescription;

        QString m_server;
        QString m_serverPath;
        QString m_username;
        QString m_password;
        int m_port = 2049;
        QString m_nfsVersion = "3";

        QString m_localPath;
        QString m_localFilesystem;

        QString m_iscsiTarget; //!< The address of the selected IQN
        quint16 m_iscsiPort = IscsiTarget::DEFAULT_PORT;
        QString m_iscsiTargetIQN;
        QString m_iscsiLUN; //!< Its description
        QString m_iscsiScsiId;
        bool m_iscsiUseChap = false;
        QString m_iscsiChapUsername;
        QString m_iscsiChapPassword;

        QString m_selectedSRUuid;

        QList<IscsiIqnInfo> m_discoveredIqns;
        QList<IscsiLunInfo> m_discoveredLuns;
        QList<FibreChannelDevice> m_discoveredFibreDevices;
        QMap<QString, QString> m_foundSRs;
        QVariantMap m_iscsiProbeSelectedConfig;
        QList<FibreChannelDevice> m_plannedFibreDevices;
        bool m_hasPlannedFibreDevices = false;
        bool m_hasEvaluatedProbeDecisions = false;

        QString m_reattachSrRef;
        bool m_forceReattach = false;
        QSharedPointer<SR> m_srToReattach;

        QGroupBox* m_provisioningGroup = nullptr;
        QRadioButton* m_standardProvisioningRadio = nullptr;
        QRadioButton* m_gfs2ProvisioningRadio = nullptr;
};

#endif // NEWSRWIZARD_H
