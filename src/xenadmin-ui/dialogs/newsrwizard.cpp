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

#include <QButtonGroup>
#include <QDateTime>
#include <QIcon>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QProgressBar>
#include <QCheckBox>
#include <QGroupBox>
#include <QRadioButton>
#include <QVBoxLayout>
#include <QTextEdit>
#include <QTextStream>
#include <QVector>
#include <QPushButton>
#include <algorithm>
#include <QSignalBlocker>
#include <QXmlStreamReader>
#include <QSizePolicy>

#include "newsrwizard.h"
#include "../globals.h"
#include "ui_newsrwizard.h"

#include "../mainwindow.h"
#include "../widgets/wizardnavigationpane.h"
#include "actionprogressdialog.h"

#include "xenlib/xencache.h"
#include "xenlib/xen/network/connection.h"
#include "xenlib/xen/actions/sr/srcreateaction.h"
#include "xenlib/xen/actions/sr/srintroduceaction.h"
#include "xenlib/xen/actions/sr/srreattachaction.h"
#include "xenlib/xen/actions/sr/srprobeaction.h"
#include "xenlib/xen/actions/delegatedasyncoperation.h"
#include "xenlib/operations/parallelaction.h"
#include "xenlib/xen/host.h"
#include "xenlib/xen/pool.h"
#include "xenlib/xen/role.h"
#include "xenlib/xen/sm.h"
#include "xenlib/xen/sr.h"
#include "xenlib/xen/xenapi/xenapi_SR.h"
#include "xenlib/xen/network/connectionsmanager.h"
#include "xenlib/alerts/iqnalert.h"
#include "xenlib/utils/misc.h"

namespace
{
    //! Why a probe has no result. It can also be cancelled, by refusing to log in as another user.
    static QString probeFailureText(const AsyncOperation* action)
    {
        const QString error = action->GetErrorMessage();
        return error.isEmpty() ? QObject::tr("Operation cancelled by user") : error;
    }

    //! \\server\share, which the smb driver expects as "server" (C# CifsFrontend.DeviceConfig)
    static QString smbShare(const QString& server, const QString& path)
    {
        QString share = path.startsWith("//") || path.startsWith("\\\\") ? path : server + "/" + path;
        return "\\\\" + share.replace('\\', '/').split('/', Qt::SkipEmptyParts).join('\\');
    }

    static bool extractProbeXmlFromFailure(const QString& error, QString& xmlOut)
    {
        if (!(error.contains("SR_BACKEND_FAILURE_90") || error.contains("SR_BACKEND_FAILURE_107")))
            return false;

        int xmlStart = error.indexOf("<?xml");
        if (xmlStart < 0)
            xmlStart = error.indexOf("<Devlist>");
        if (xmlStart < 0)
            return false;

        int xmlEnd = error.lastIndexOf("</Devlist>");
        if (xmlEnd >= 0)
            xmlEnd += QString("</Devlist>").size();
        else
            xmlEnd = error.length();

        if (xmlEnd <= xmlStart)
            return false;

        xmlOut = error.mid(xmlStart, xmlEnd - xmlStart).trimmed();
        return !xmlOut.isEmpty();
    }
}

NewSRWizard::NewSRWizard(XenConnection* connection, MainWindow* parent) : QWizard(parent), m_connection(connection), ui(new Ui::NewSRWizard)
{
    this->ui->setupUi(this);
    this->setWindowTitle(tr("New Storage Repository"));
    this->setWindowIcon(QIcon(":/icons/storage-32.png"));
    this->setWizardStyle(QWizard::ModernStyle);
    this->setOption(QWizard::HaveHelpButton, true);
    this->setOption(QWizard::HelpButtonOnRight, false);
    this->setMinimumSize(800, 600);

    this->setupPages();
    this->setupNavigationPane();
    this->initializeTypePage();
    this->initializeNamePage();
    this->initializeConfigurationPage();
    this->initializeSummaryPage();

    this->connect(this, &QWizard::currentIdChanged, this, &NewSRWizard::onPageChanged);

    this->onSRTypeChanged();
    this->updateNavigationSelection();
}

NewSRWizard::NewSRWizard(XenConnection* connection, const QSharedPointer<SR>& srToReattach, MainWindow* parent) : NewSRWizard(connection, parent)
{
    this->applyReattachDefaults(srToReattach);
}

NewSRWizard::~NewSRWizard()
{
    delete this->ui;
}

void NewSRWizard::SetInitialSrType(SRType srType, bool lockTypes)
{
    this->setSrTypeSelection(srType, lockTypes);
}

void NewSRWizard::setupPages()
{
    this->setPage(Page_Type, this->ui->pageType);
    this->setPage(Page_NameDescription, this->ui->pageName);
    this->setPage(Page_Configuration, this->ui->pageConfiguration);
    this->setPage(Page_Summary, this->ui->pageSummary);

    if (!Role::ConnectionRequiresRbac(this->m_connection))
        this->removePage(Page_Rbac);
    this->setupRbacPage(false);
    this->setStartId(this->page(Page_Rbac) ? Page_Rbac : Page_Type);
}

void NewSRWizard::setupRbacPage(bool reattach)
{
    if (!this->page(Page_Rbac))
        return;

    // C# NewSRWizard. Which of the ways to attach an SR it will be isn't known yet; they need the same role.
    WizardRbacCheck check;
    if (reattach)
    {
        this->ui->pageRbac->SetDescription(tr("Before you can proceed through this wizard, role-based security checks are made to ensure that you have "
                                            "sufficient privileges to attach storage repositories and use all the features in this wizard."));
        check.warningMessage = tr("A %1 user cannot attach SRs. Log in as a different user with sufficient privileges and try again.");
        check.methods = QStringList{"SR.probe", "SR.probe_ext", "SR.introduce", "SR.forget", "SR.set_name_label", "SR.set_name_description",
                                    "PBD.create", "PBD.plug"};
    } else
    {
        this->ui->pageRbac->SetDescription(tr("Before you can proceed through this wizard, role-based security checks are made to ensure that you have "
                                            "sufficient privileges to create new storage repositories and use all the features in this wizard."));
        check.warningMessage = tr("A %1 user cannot create new SRs. Log in as a different user with sufficient privileges and try again.");
        check.methods = QStringList{"SR.probe", "SR.probe_ext", "SR.create", "SR.set_other_config", "SR.forget", "PBD.plug", "PBD.unplug"};
    }
    this->ui->pageRbac->SetPermissionChecks({this->m_connection}, {check});
}

void NewSRWizard::setupNavigationPane()
{
    this->m_navigationPane = new WizardNavigationPane(this);
    QVector<WizardNavigationPane::Step> steps = {
        {tr("Type"), QIcon()},
        {tr("Name"), QIcon()},
        {tr("Location"), QIcon()},
        {tr("Summary"), QIcon()},
    };
    if (this->page(Page_Rbac))
        steps.prepend({tr("Permission Checks"), QIcon()});
    this->m_navigationPane->setSteps(steps);
    this->setSideWidget(this->m_navigationPane);
}

void NewSRWizard::initializeTypePage()
{
    this->m_typeButtonGroup = new QButtonGroup(this);
    this->m_typeButtonGroup->addButton(this->ui->nfsRadio, static_cast<int>(SRType::NFS));
    this->m_typeButtonGroup->addButton(this->ui->iscsiRadio, static_cast<int>(SRType::iSCSI));
    this->m_typeButtonGroup->addButton(this->ui->localStorageRadio, static_cast<int>(SRType::LocalStorage));
    this->m_typeButtonGroup->addButton(this->ui->cifsRadio, static_cast<int>(SRType::CIFS));
    this->m_typeButtonGroup->addButton(this->ui->hbaRadio, static_cast<int>(SRType::HBA));
    this->m_typeButtonGroup->addButton(this->ui->fcoeRadio, static_cast<int>(SRType::FCoE));
    this->m_typeButtonGroup->addButton(this->ui->nfsIsoRadio, static_cast<int>(SRType::NFS_ISO));
    this->m_typeButtonGroup->addButton(this->ui->cifsIsoRadio, static_cast<int>(SRType::CIFS_ISO));

    this->connect(this->m_typeButtonGroup, QOverload<QAbstractButton*>::of(&QButtonGroup::buttonClicked), this, &NewSRWizard::onSRTypeChanged);
}

void NewSRWizard::initializeNamePage()
{
    this->connect(this->ui->nameLineEdit, &QLineEdit::textChanged, this, &NewSRWizard::onNameTextChanged);
}

void NewSRWizard::initializeConfigurationPage()
{
    this->connect(this->ui->serverLineEdit, &QLineEdit::textChanged, this, &NewSRWizard::onConfigurationChanged);
    this->connect(this->ui->serverPathLineEdit, &QLineEdit::textChanged, this, &NewSRWizard::onConfigurationChanged);
    this->connect(this->ui->serverLineEdit, &QLineEdit::textChanged, this, &NewSRWizard::resetNetworkScan);
    this->connect(this->ui->serverPathLineEdit, &QLineEdit::textChanged, this, &NewSRWizard::resetNetworkScan);
    this->connect(this->ui->usernameLineEdit, &QLineEdit::textChanged, this, &NewSRWizard::onConfigurationChanged);
    this->connect(this->ui->passwordLineEdit, &QLineEdit::textChanged, this, &NewSRWizard::onConfigurationChanged);
    this->connect(this->ui->portSpinBox, QOverload<int>::of(&QSpinBox::valueChanged), this, &NewSRWizard::onConfigurationChanged);
    this->connect(this->ui->testConnectionButton, &QPushButton::clicked, this, &NewSRWizard::onTestConnection);
    this->connect(this->ui->createNewSRRadio, &QRadioButton::toggled, this, &NewSRWizard::onCreateNewSRToggled);
    this->connect(this->ui->existingSRsList, &QListWidget::itemSelectionChanged, this, &NewSRWizard::onExistingSRSelected);

    this->connect(this->ui->iscsiTargetLineEdit, &QLineEdit::textChanged, this, &NewSRWizard::onIscsiTargetChanged);
    this->connect(this->ui->scanISCSIButton, &QPushButton::clicked, this, &NewSRWizard::onScanISCSITarget);
    this->connect(this->ui->iscsiIqnComboBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &NewSRWizard::onISCSIIqnSelected);
    this->connect(this->ui->iscsiLunComboBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &NewSRWizard::onISCSILunSelected);
    this->connect(this->ui->iscsiChapCheckBox, &QCheckBox::toggled, this, &NewSRWizard::onChapToggled);

    this->fillLocalHosts();
    this->connect(this->ui->localHostComboBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &NewSRWizard::onConfigurationChanged);
    this->connect(this->ui->localPathLineEdit, &QLineEdit::textChanged, this, &NewSRWizard::onConfigurationChanged);
    this->connect(this->ui->filesystemComboBox, &QComboBox::currentTextChanged, this, &NewSRWizard::onConfigurationChanged);

    this->connect(this->ui->scanFibreButton, &QPushButton::clicked, this, &NewSRWizard::onScanFibreDevices);
    this->connect(this->ui->selectAllFibreButton, &QPushButton::clicked, this, &NewSRWizard::onSelectAllFibreDevices);
    this->connect(this->ui->clearAllFibreButton, &QPushButton::clicked, this, &NewSRWizard::onClearAllFibreDevices);
    this->connect(this->ui->fibreDevicesList, &QListWidget::itemSelectionChanged, this, &NewSRWizard::onFibreDeviceSelectionChanged);
    this->connect(this->ui->nfsVersionComboBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &NewSRWizard::onConfigurationChanged);
    this->ui->connectionStatusLabel->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    this->ui->connectionStatusLabel->setWordWrap(true);
    this->ui->connectionStatusLabel->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    this->ui->connectionStatusLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::MinimumExpanding);
    this->ui->connectionStatusLabel->setMinimumHeight(this->ui->connectionStatusLabel->fontMetrics().lineSpacing() * 3);

    // C# has a dedicated provisioning page for iSCSI/HBA (default SR type vs clustered gfs2).
    // Keep the same behavior in Qt using an inline group on the configuration page.
    this->m_provisioningGroup = new QGroupBox(tr("Provisioning"), this->ui->pageConfiguration);
    this->m_standardProvisioningRadio = new QRadioButton(tr("Standard storage (default)"), this->m_provisioningGroup);
    this->m_gfs2ProvisioningRadio = new QRadioButton(tr("Clustered storage (gfs2)"), this->m_provisioningGroup);
    this->m_standardProvisioningRadio->setChecked(true);

    auto* provisioningLayout = new QVBoxLayout(this->m_provisioningGroup);
    provisioningLayout->addWidget(this->m_standardProvisioningRadio);
    provisioningLayout->addWidget(this->m_gfs2ProvisioningRadio);

    if (auto* configLayout = qobject_cast<QVBoxLayout*>(this->ui->pageConfiguration->layout()))
    {
        configLayout->insertWidget(0, this->m_provisioningGroup);
    }

    this->connect(this->m_standardProvisioningRadio, &QRadioButton::toggled, this, &NewSRWizard::onConfigurationChanged);
    this->connect(this->m_gfs2ProvisioningRadio, &QRadioButton::toggled, this, &NewSRWizard::onConfigurationChanged);

    this->resetISCSIState();
    this->resetFibreState();
    this->updateNetworkReattachUI(false);
    this->updateConfigurationSection();
}

void NewSRWizard::initializeSummaryPage()
{
    this->ui->creationProgressBar->setVisible(false);
    this->ui->creationStatusLabel->clear();
}

void NewSRWizard::onPageChanged(int pageId)
{
    this->updateNavigationSelection();

    if (pageId == Page_NameDescription)
    {
        if (!this->m_forceReattach)
            this->generateDefaultName();
        this->ui->nameLineEdit->setFocus();
        this->ui->nameLineEdit->selectAll();
    }

    if (pageId == Page_Configuration)
    {
        // C# LVMoISCSI.PageLoadedCore runs HelpersGUI.PerformIQNCheck
        if (this->m_selectedSRType == SRType::iSCSI)
            XenLib::IqnAlert::PerformCheck(Xen::ConnectionsManager::instance()->GetAllConnections());
        this->updateConfigurationSection();
    }

    if (pageId == Page_Summary)
    {
        this->collectNameAndDescription();
        this->collectConfiguration();
        this->nameFibreDevices();
        this->updateSummary();
    }
}

void NewSRWizard::onSRTypeChanged()
{
    if (!this->m_typeButtonGroup)
        return;
    this->clearPlannedProbeSelections();

    int id = this->m_typeButtonGroup->checkedId();
    if (id < 0)
        id = static_cast<int>(SRType::NFS);

    this->m_selectedSRType = static_cast<SRType>(id);

    QString description;
    switch (this->m_selectedSRType)
    {
        case SRType::NFS:
            description = tr("Create a storage repository using Network File System (NFS). "
                             "NFS allows you to store virtual machine disks on a remote NFS server. "
                             "This is useful for shared storage between multiple hosts.");
            break;
        case SRType::iSCSI:
            description = tr("Create a storage repository using Internet Small Computer Systems Interface (iSCSI). "
                             "iSCSI allows you to access remote storage over a network using standard Ethernet infrastructure. "
                             "This provides high-performance shared storage.");
            break;
        case SRType::LocalStorage:
            description = tr("Create a storage repository using local disk storage. "
                             "This uses storage devices directly attached to the host server. "
                             "Local storage cannot be shared between multiple hosts.");
            break;
        case SRType::CIFS:
            description = tr("Create a storage repository using Common Internet File System (CIFS/SMB). "
                             "CIFS allows you to store virtual machine disks on a Windows file server "
                             "or Samba share.");
            break;
        case SRType::HBA:
            description = tr("Create a storage repository using Hardware Host Bus Adapter (HBA). "
                             "This provides direct access to Fibre Channel storage devices "
                             "through dedicated hardware adapters.");
            break;
        case SRType::FCoE:
            description = tr("Create a storage repository using Fibre Channel over Ethernet (FCoE). "
                             "FCoE allows Fibre Channel storage traffic to run over standard Ethernet networks, "
                             "providing high-performance storage connectivity.");
            break;
        case SRType::NFS_ISO:
            description = tr("Create an ISO library using Network File System (NFS). "
                             "This allows you to store and access ISO images "
                             "on a remote NFS server for virtual machine installations.");
            break;
        case SRType::CIFS_ISO:
            description = tr("Create an ISO library using CIFS/SMB file sharing. "
                             "This allows you to store and access ISO images "
                             "on a Windows file server or Samba share.");
            break;
    }

    this->ui->typeDescriptionText->setPlainText(description);
    this->resetNetworkScan();
    this->updateConfigurationSection();

    if (QWizardPage* typePage = this->page(Page_Type))
        emit typePage->completeChanged();
}

void NewSRWizard::onNameTextChanged()
{
    if (QWizardPage* namePage = this->page(Page_NameDescription))
        emit namePage->completeChanged();
}

void NewSRWizard::onConfigurationChanged()
{
    this->clearPlannedProbeSelections();
    if (QWizardPage* configPage = this->page(Page_Configuration))
        emit configPage->completeChanged();
}

bool NewSRWizard::validateCurrentPage()
{
    switch (this->currentId())
    {
        case Page_Type:
            return this->validateTypePage();
        case Page_NameDescription:
            return this->validateNamePage();
        case Page_Configuration:
            return this->validateConfigurationPage();
        default:
            return QWizard::validateCurrentPage();
    }
}

bool NewSRWizard::validateTypePage() const
{
    return this->m_typeButtonGroup && this->m_typeButtonGroup->checkedButton();
}

bool NewSRWizard::validateNamePage() const
{
    return !this->ui->nameLineEdit->text().trimmed().isEmpty() || this->warnIncomplete(tr("Enter a name for the storage repository."));
}

bool NewSRWizard::warnIncomplete(const QString& message) const
{
    QMessageBox::warning(const_cast<NewSRWizard*>(this), this->windowTitle(), message);
    return false;
}

bool NewSRWizard::validateConfigurationPage() const
{
    NewSRWizard* self = const_cast<NewSRWizard*>(this);
    switch (this->m_selectedSRType)
    {
        case SRType::NFS:
        case SRType::NFS_ISO:
        case SRType::CIFS:
        case SRType::CIFS_ISO:
            if (!this->validateNetworkConfig())
                return false;
            // C# VHDoNFS.EnableNext. Without a selection a new SR would be created
            if (!this->m_forceReattach && this->ui->reattachExistingSRRadio->isChecked() && this->ui->existingSRsList->selectedItems().isEmpty())
            {
                QMessageBox::warning(self, this->windowTitle(), tr("Select the storage repository to reattach."));
                return false;
            }
            return true;
        case SRType::iSCSI:
            if (!this->validateISCSIConfig())
                return false;
            return self->evaluateIscsiProbeDecision();
        case SRType::LocalStorage:
            return this->validateLocalConfig();
        case SRType::HBA:
        case SRType::FCoE:
            if (!this->validateFibreConfig())
                return false;
            return self->evaluateFibreProbeDecision();
    }
    return false;
}

void NewSRWizard::generateDefaultName()
{
    if (!this->ui->nameLineEdit->text().trimmed().isEmpty())
        return;

    QString defaultName;
    switch (this->m_selectedSRType)
    {
        case SRType::NFS:
            defaultName = tr("NFS Storage");
            break;
        case SRType::iSCSI:
            defaultName = tr("iSCSI Storage");
            break;
        case SRType::LocalStorage:
            defaultName = tr("Local Storage");
            break;
        case SRType::CIFS:
            defaultName = tr("CIFS Storage");
            break;
        case SRType::HBA:
            defaultName = tr("HBA Storage");
            break;
        case SRType::FCoE:
            defaultName = tr("FCoE Storage");
            break;
        case SRType::NFS_ISO:
            defaultName = tr("NFS ISO Library");
            break;
        case SRType::CIFS_ISO:
            defaultName = tr("CIFS ISO Library");
            break;
    }

    QString timestamp = QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm");
    this->ui->nameLineEdit->setText(QString("%1 (%2)").arg(defaultName, timestamp));
}

void NewSRWizard::collectNameAndDescription()
{
    this->m_srName = this->ui->nameLineEdit->text().trimmed();
    this->m_srDescription = this->ui->descriptionTextEdit->toPlainText().trimmed();

    // Match C# auto-description behavior: when description is empty, derive it from location/config.
    if (this->m_srDescription.isEmpty())
    {
        const QString server = this->ui->serverLineEdit->text().trimmed();
        QString serverPath = this->ui->serverPathLineEdit->text().trimmed();
        const QString localPath = this->ui->localPathLineEdit->text().trimmed();

        switch (this->m_selectedSRType)
        {
            case SRType::NFS:
            case SRType::CIFS:
                if (!server.isEmpty() && !serverPath.isEmpty())
                    this->m_srDescription = QString("%1:%2").arg(server, serverPath);
                break;
            case SRType::NFS_ISO:
                if (!server.isEmpty() && !serverPath.isEmpty())
                {
                    if (!serverPath.startsWith(":") && !serverPath.startsWith("/"))
                        serverPath.prepend('/');
                    this->m_srDescription = QString("%1:%2").arg(server, serverPath);
                }
                break;
            case SRType::CIFS_ISO:
                if (!server.isEmpty() && !serverPath.isEmpty())
                {
                    QString location = serverPath;
                    if (!location.startsWith("//"))
                    {
                        const QString normalizedPath = location.startsWith("/") ? location.mid(1) : location;
                        location = QString("//%1/%2").arg(server, normalizedPath);
                    }
                    this->m_srDescription = location;
                }
                break;
            case SRType::LocalStorage:
                if (!localPath.isEmpty())
                    this->m_srDescription = localPath;
                break;
            case SRType::iSCSI:
            {
                const IscsiIqnInfo* iqn = this->selectedIscsiIqn();
                if (iqn && this->selectedIscsiLun())
                    this->m_srDescription = QString("%1, %2, %3").arg(iqn->ipAddress, iqn->targetIQN, this->ui->iscsiLunComboBox->currentText());
                break;
            }
            case SRType::HBA:
            case SRType::FCoE:
                break;
        }
    }
}

void NewSRWizard::collectConfiguration()
{
    this->m_server = this->ui->serverLineEdit->text().trimmed();
    this->m_serverPath = this->ui->serverPathLineEdit->text().trimmed();
    this->m_username = this->ui->usernameLineEdit->text().trimmed();
    this->m_password = this->ui->passwordLineEdit->text();
    this->m_port = this->ui->portSpinBox->value();
    this->m_nfsVersion = this->getSelectedNfsVersion();
    this->m_localPath = this->ui->localPathLineEdit->text().trimmed();
    this->m_localFilesystem = this->ui->filesystemComboBox->currentText();

    const IscsiIqnInfo* iqn = this->selectedIscsiIqn();
    this->m_iscsiTarget = iqn ? iqn->ipAddress : QString();
    this->m_iscsiPort = iqn ? iqn->port : IscsiTarget::DEFAULT_PORT;
    this->m_iscsiTargetIQN = iqn ? iqn->targetIQN : QString();
    const IscsiLunInfo* lun = this->selectedIscsiLun();
    this->m_iscsiLUN = lun ? this->ui->iscsiLunComboBox->currentText() : QString();
    this->m_iscsiScsiId = lun ? lun->scsiId : QString();

    this->m_iscsiUseChap = this->ui->iscsiChapCheckBox->isChecked();
    this->m_iscsiChapUsername = this->ui->iscsiChapUsernameLineEdit->text().trimmed();
    this->m_iscsiChapPassword = this->ui->iscsiChapPasswordLineEdit->text();

    if (this->m_forceReattach && this->m_srToReattach)
    {
        this->m_selectedSRUuid = this->m_srToReattach ? this->m_srToReattach->GetUUID() : QString();
    } else if (this->m_selectedSRType == SRType::iSCSI)
    {
        // Keep the SR that evaluateIscsiProbeDecision() found and the user chose to reattach
    } else if (this->ui->reattachExistingSRRadio->isChecked() && !this->ui->existingSRsList->selectedItems().isEmpty())
    {
        this->m_selectedSRUuid = this->ui->existingSRsList->selectedItems().first()->data(Qt::UserRole).toString();
    } else
    {
        this->m_selectedSRUuid.clear();
    }
}

void NewSRWizard::updateNavigationSelection()
{
    if (this->m_navigationPane)
        this->m_navigationPane->setCurrentStep(this->page(Page_Rbac) ? this->currentId() : this->currentId() - Page_Type);
}

void NewSRWizard::updateConfigurationSection()
{
    this->hideAllConfigurations();
    this->clearPlannedProbeSelections();

    if (this->m_provisioningGroup)
    {
        const bool showProvisioning = this->m_selectedSRType == SRType::iSCSI || this->m_selectedSRType == SRType::HBA;
        this->m_provisioningGroup->setVisible(showProvisioning);
        if (!showProvisioning && this->m_standardProvisioningRadio)
            this->m_standardProvisioningRadio->setChecked(true);
    }

    switch (this->m_selectedSRType)
    {
        case SRType::NFS:
            this->ui->networkConfigGroup->setVisible(true);
            this->ui->portSpinBox->setValue(2049);
            this->ui->usernameLineEdit->setVisible(false);
            this->ui->passwordLineEdit->setVisible(false);
            this->ui->networkLayout->labelForField(this->ui->usernameLineEdit)->setVisible(false);
            this->ui->networkLayout->labelForField(this->ui->passwordLineEdit)->setVisible(false);
            if (this->ui->nfsVersionLabel && this->ui->nfsVersionComboBox)
            {
                const QString currentVersion = this->getSelectedNfsVersion();
                QSignalBlocker blocker(this->ui->nfsVersionComboBox);
                this->ui->nfsVersionComboBox->clear();
                this->ui->nfsVersionComboBox->addItem(tr("NFSv3"), "3");
                this->ui->nfsVersionComboBox->addItem(tr("NFSv4"), "4");
                if (this->m_selectedSRType == SRType::NFS)
                    this->ui->nfsVersionComboBox->addItem(tr("NFSv4.1"), "4.1");
                int selectedIndex = this->ui->nfsVersionComboBox->findData(currentVersion);
                if (selectedIndex < 0)
                    selectedIndex = 0;
                this->ui->nfsVersionComboBox->setCurrentIndex(selectedIndex);
                this->ui->nfsVersionLabel->setVisible(true);
                this->ui->nfsVersionComboBox->setVisible(true);
            }
            this->ui->testConnectionButton->setVisible(true);
            this->ui->statusLabel->setVisible(true);
            this->ui->connectionStatusLabel->setVisible(true);
            this->ui->createNewSRRadio->setVisible(true);
            this->ui->reattachExistingSRRadio->setVisible(true);
            break;
        case SRType::NFS_ISO:
            this->ui->networkConfigGroup->setVisible(true);
            this->ui->portSpinBox->setValue(2049);
            this->ui->usernameLineEdit->setVisible(false);
            this->ui->passwordLineEdit->setVisible(false);
            this->ui->networkLayout->labelForField(this->ui->usernameLineEdit)->setVisible(false);
            this->ui->networkLayout->labelForField(this->ui->passwordLineEdit)->setVisible(false);
            if (this->ui->nfsVersionLabel && this->ui->nfsVersionComboBox)
            {
                const QString currentVersion = this->getSelectedNfsVersion();
                QSignalBlocker blocker(this->ui->nfsVersionComboBox);
                this->ui->nfsVersionComboBox->clear();
                this->ui->nfsVersionComboBox->addItem(tr("NFSv3"), "3");
                this->ui->nfsVersionComboBox->addItem(tr("NFSv4"), "4");
                int selectedIndex = this->ui->nfsVersionComboBox->findData(currentVersion);
                if (selectedIndex < 0)
                    selectedIndex = 0;
                this->ui->nfsVersionComboBox->setCurrentIndex(selectedIndex);
                this->ui->nfsVersionLabel->setVisible(true);
                this->ui->nfsVersionComboBox->setVisible(true);
            }
            this->ui->testConnectionButton->setVisible(false);
            this->ui->statusLabel->setVisible(false);
            this->ui->connectionStatusLabel->setVisible(false);
            this->ui->createNewSRRadio->setVisible(false);
            this->ui->reattachExistingSRRadio->setVisible(false);
            this->ui->createNewSRRadio->setChecked(true);
            break;
        case SRType::CIFS:
            this->ui->networkConfigGroup->setVisible(true);
            this->ui->portSpinBox->setValue(445);
            this->ui->usernameLineEdit->setVisible(true);
            this->ui->passwordLineEdit->setVisible(true);
            this->ui->networkLayout->labelForField(this->ui->usernameLineEdit)->setVisible(true);
            this->ui->networkLayout->labelForField(this->ui->passwordLineEdit)->setVisible(true);
            if (this->ui->nfsVersionLabel && this->ui->nfsVersionComboBox)
            {
                this->ui->nfsVersionLabel->setVisible(false);
                this->ui->nfsVersionComboBox->setVisible(false);
            }
            this->ui->testConnectionButton->setVisible(true);
            this->ui->statusLabel->setVisible(true);
            this->ui->connectionStatusLabel->setVisible(true);
            this->ui->createNewSRRadio->setVisible(true);
            this->ui->reattachExistingSRRadio->setVisible(true);
            break;
        case SRType::CIFS_ISO:
            this->ui->networkConfigGroup->setVisible(true);
            this->ui->portSpinBox->setValue(445);
            this->ui->usernameLineEdit->setVisible(true);
            this->ui->passwordLineEdit->setVisible(true);
            this->ui->networkLayout->labelForField(this->ui->usernameLineEdit)->setVisible(true);
            this->ui->networkLayout->labelForField(this->ui->passwordLineEdit)->setVisible(true);
            if (this->ui->nfsVersionLabel && this->ui->nfsVersionComboBox)
            {
                this->ui->nfsVersionLabel->setVisible(false);
                this->ui->nfsVersionComboBox->setVisible(false);
            }
            this->ui->testConnectionButton->setVisible(false);
            this->ui->statusLabel->setVisible(false);
            this->ui->connectionStatusLabel->setVisible(false);
            this->ui->createNewSRRadio->setVisible(false);
            this->ui->reattachExistingSRRadio->setVisible(false);
            this->ui->createNewSRRadio->setChecked(true);
            break;
        case SRType::iSCSI:
            this->resetISCSIState();
            this->ui->iscsiConfigGroup->setVisible(true);
            if (this->ui->nfsVersionLabel && this->ui->nfsVersionComboBox)
            {
                this->ui->nfsVersionLabel->setVisible(false);
                this->ui->nfsVersionComboBox->setVisible(false);
            }
            this->ui->testConnectionButton->setVisible(false);
            this->ui->statusLabel->setVisible(false);
            this->ui->connectionStatusLabel->setVisible(false);
            this->ui->createNewSRRadio->setVisible(false);
            this->ui->reattachExistingSRRadio->setVisible(false);
            break;
        case SRType::LocalStorage:
            this->ui->localConfigGroup->setVisible(true);
            // An SR that is attached again gets its connections on all servers
            this->ui->localHostLabel->setVisible(!this->m_forceReattach);
            this->ui->localHostComboBox->setVisible(!this->m_forceReattach);
            if (this->ui->nfsVersionLabel && this->ui->nfsVersionComboBox)
            {
                this->ui->nfsVersionLabel->setVisible(false);
                this->ui->nfsVersionComboBox->setVisible(false);
            }
            this->ui->testConnectionButton->setVisible(false);
            this->ui->statusLabel->setVisible(false);
            this->ui->connectionStatusLabel->setVisible(false);
            this->ui->createNewSRRadio->setVisible(false);
            this->ui->reattachExistingSRRadio->setVisible(false);
            break;
        case SRType::HBA:
        case SRType::FCoE:
            this->resetFibreState();
            this->ui->fibreConfigGroup->setVisible(true);
            this->ui->fibreConfigGroup->setTitle(this->m_selectedSRType == SRType::HBA ? tr("HBA Configuration") : tr("FCoE Configuration"));
            if (this->ui->nfsVersionLabel && this->ui->nfsVersionComboBox)
            {
                this->ui->nfsVersionLabel->setVisible(false);
                this->ui->nfsVersionComboBox->setVisible(false);
            }
            this->ui->testConnectionButton->setVisible(false);
            this->ui->statusLabel->setVisible(false);
            this->ui->connectionStatusLabel->setVisible(false);
            this->ui->createNewSRRadio->setVisible(false);
            this->ui->reattachExistingSRRadio->setVisible(false);
            break;
    }

    if (!(this->m_selectedSRType == SRType::NFS || this->m_selectedSRType == SRType::CIFS))
    {
        this->updateNetworkReattachUI(false);
    }

    this->onConfigurationChanged();
}

void NewSRWizard::hideAllConfigurations()
{
    this->ui->networkConfigGroup->setVisible(false);
    this->ui->iscsiConfigGroup->setVisible(false);
    this->ui->localConfigGroup->setVisible(false);
    this->ui->fibreConfigGroup->setVisible(false);
}

bool NewSRWizard::validateNetworkConfig() const
{
    if (!this->ui->networkConfigGroup->isVisible())
        return false;

    if (this->ui->serverLineEdit->text().trimmed().isEmpty() || this->ui->serverPathLineEdit->text().trimmed().isEmpty())
        return this->warnIncomplete(tr("Enter the server and the path of the storage."));

    return true;
}

bool NewSRWizard::validateISCSIConfig() const
{
    if (!this->ui->iscsiConfigGroup->isVisible())
        return false;

    return (this->selectedIscsiIqn() && this->selectedIscsiLun()) || this->warnIncomplete(tr("Scan the target, then select an IQN and a LUN."));
}

bool NewSRWizard::validateLocalConfig() const
{
    if (!this->ui->localConfigGroup->isVisible())
        return false;

    return !this->ui->localPathLineEdit->text().trimmed().isEmpty() || this->warnIncomplete(tr("Enter the device or path of the storage."));
}

bool NewSRWizard::validateFibreConfig() const
{
    if (!this->ui->fibreConfigGroup->isVisible())
        return false;

    for (int i = 0; i < this->ui->fibreDevicesList->count(); ++i)
    {
        QListWidgetItem* item = this->ui->fibreDevicesList->item(i);
        if (item && item->checkState() == Qt::Checked)
            return true;
    }
    return this->warnIncomplete(tr("Select at least one device."));
}

void NewSRWizard::resetISCSIState()
{
    this->resetIscsiIqns(tr("Click 'Scan Target' to discover IQNs"));

    this->ui->iscsiChapCheckBox->setChecked(false);
    this->ui->iscsiChapUsernameLineEdit->setEnabled(false);
    this->ui->iscsiChapUsernameLineEdit->clear();
    this->ui->iscsiChapPasswordLineEdit->setEnabled(false);
    this->ui->iscsiChapPasswordLineEdit->clear();
}

void NewSRWizard::resetFibreState()
{
    this->ui->fibreDevicesList->clear();
    this->ui->fibreStatusLabel->clear();
    this->ui->fibreStatusLabel->setVisible(false);
    this->ui->selectAllFibreButton->setEnabled(false);
    this->ui->clearAllFibreButton->setEnabled(false);
    this->m_discoveredFibreDevices.clear();
}

void NewSRWizard::updateNetworkReattachUI(bool enabled)
{
    this->ui->reattachExistingSRRadio->setEnabled(enabled);
    this->ui->existingSRsLabel->setVisible(enabled);
    this->ui->existingSRsList->setVisible(enabled);

    if (!enabled)
    {
        this->ui->createNewSRRadio->setChecked(true);
        this->ui->existingSRsList->clear();
    }
}

// What was found at another location must not be attached from this one (C# NfsServerPathTextBox_TextChanged)
void NewSRWizard::resetNetworkScan()
{
    if (this->m_forceReattach)
        return;

    this->updateNetworkReattachUI(false);
    this->ui->connectionStatusLabel->clear();
}

void NewSRWizard::applyReattachDefaults(const QSharedPointer<SR>& srToReattach)
{
    if (!srToReattach)
        return;

    this->m_srToReattach = srToReattach;
    this->m_forceReattach = true;
    this->m_reattachSrRef = srToReattach->OpaqueRef();

    this->setWindowTitle(tr("Attach Storage Repository"));
    this->setupRbacPage(true);

    this->m_srName = srToReattach->GetName();
    this->m_srDescription = srToReattach->GetDescription();
    this->ui->nameLineEdit->setText(this->m_srName);
    this->ui->descriptionTextEdit->setPlainText(this->m_srDescription);

    if (this->ui->createNewSRRadio)
        this->ui->createNewSRRadio->setEnabled(false);
    if (this->ui->reattachExistingSRRadio)
    {
        this->ui->reattachExistingSRRadio->setChecked(true);
        this->ui->reattachExistingSRRadio->setEnabled(false);
    }
    if (this->ui->existingSRsLabel)
        this->ui->existingSRsLabel->setVisible(false);
    if (this->ui->existingSRsList)
    {
        this->ui->existingSRsList->clear();
        this->ui->existingSRsList->setVisible(false);
    }

    const QList<SRType> types = GetReattachTypes(srToReattach);
    this->setSrTypeSelection(types.value(0, SRType::LocalStorage), false);
    for (QAbstractButton* button : this->m_typeButtonGroup->buttons())
        button->setEnabled(types.contains(static_cast<SRType>(this->m_typeButtonGroup->id(button))));
    if (srToReattach->GetType() == "gfs2")
        this->m_gfs2ProvisioningRadio->setChecked(true);
}

QList<SRType> NewSRWizard::GetReattachTypes(const QSharedPointer<SR>& sr)
{
    // C# ChooseSrTypePage.PopulatePage and SrWizardType.PossibleTypes
    const QString type = sr ? sr->GetType() : QString();
    if (type == "nfs")
        return {SRType::NFS};
    if (type == "smb")
        return {SRType::CIFS};
    if (type == "lvmoiscsi")
        return {SRType::iSCSI};
    if (type == "lvmohba")
        return {SRType::HBA};
    if (type == "lvmofcoe")
        return {SRType::FCoE};
    if (type == "gfs2") // The SR doesn't say what it is connected with
        return {SRType::iSCSI, SRType::HBA};
    if (type == "ext" || type == "lvm" || type == "xfs" || type == "largeblock")
        return {SRType::LocalStorage};
    if (type == "iso")
    {
        const QString isoType = sr->SMConfig().value("iso_type").toString();
        if (isoType == "cifs")
            return {SRType::CIFS_ISO};
        if (isoType == "nfs_iso")
            return {SRType::NFS_ISO};
        return {SRType::NFS_ISO, SRType::CIFS_ISO};
    }
    return {};
}

void NewSRWizard::setSrTypeSelection(SRType srType, bool lockTypes)
{
    this->m_selectedSRType = srType;

    if (this->m_typeButtonGroup)
    {
        QAbstractButton* button = this->m_typeButtonGroup->button(static_cast<int>(srType));
        if (button)
            button->setChecked(true);
    }
    else
    {
        return;
    }

    if (lockTypes)
    {
        for (QAbstractButton* button : this->m_typeButtonGroup->buttons())
        {
            button->setEnabled(button->isChecked());
        }
    }

    this->onSRTypeChanged();
}

void NewSRWizard::onTestConnection()
{
    auto setStatus = [this](const QString& text, const QString& color)
    {
        this->ui->connectionStatusLabel->setText(text);
        this->ui->connectionStatusLabel->setToolTip(text);
        this->ui->connectionStatusLabel->setStyleSheet(QString("QLabel { color: %1; }").arg(color));
    };

    setStatus(tr("Scanning server..."), "blue");
    this->ui->testConnectionButton->setEnabled(false);

    if (!this->m_connection || !this->m_connection->GetCache())
    {
        setStatus(tr("Error: Not connected to XenServer"), "red");
        this->ui->testConnectionButton->setEnabled(true);
        return;
    }

    QList<QVariantMap> pools = this->m_connection->GetCache()->GetAllData("pool");
    if (pools.isEmpty())
    {
        setStatus(tr("Error: Failed to get pool information"), "red");
        this->ui->testConnectionButton->setEnabled(true);
        return;
    }

    QString masterRef = pools.first().value("master").toString();

    QVariantMap deviceConfig;
    QString server = this->ui->serverLineEdit->text().trimmed();
    QString serverPath = this->ui->serverPathLineEdit->text().trimmed();
    if (server.isEmpty() || serverPath.isEmpty())
    {
        setStatus(tr("Error: Server and path are required"), "red");
        this->ui->testConnectionButton->setEnabled(true);
        return;
    }

    if (this->m_selectedSRType == SRType::NFS)
    {
        deviceConfig["server"] = server;
        deviceConfig["serverpath"] = serverPath;
        deviceConfig["probeversion"] = "";
    } else if (this->m_selectedSRType == SRType::CIFS)
    {
        deviceConfig["server"] = smbShare(server, serverPath);
        if (!this->ui->usernameLineEdit->text().isEmpty())
            deviceConfig["username"] = this->ui->usernameLineEdit->text().trimmed();
        if (!this->ui->passwordLineEdit->text().isEmpty())
            deviceConfig["password"] = this->ui->passwordLineEdit->text();
    } else if (this->m_selectedSRType == SRType::NFS_ISO)
    {
        QString location = serverPath;
        if (!location.startsWith(":") && !location.startsWith("/"))
            location.prepend('/');
        deviceConfig["location"] = QString("%1:%2").arg(server, location);
        deviceConfig["type"] = "nfs_iso";
    } else if (this->m_selectedSRType == SRType::CIFS_ISO)
    {
        QString location = serverPath;
        if (!location.startsWith("//"))
        {
            const QString normalizedPath = location.startsWith("/") ? location.mid(1) : location;
            location = QString("//%1/%2").arg(server, normalizedPath);
        }
        deviceConfig["location"] = location;
        deviceConfig["type"] = "cifs";
        if (!this->ui->usernameLineEdit->text().isEmpty())
            deviceConfig["username"] = this->ui->usernameLineEdit->text().trimmed();
        if (!this->ui->passwordLineEdit->text().isEmpty())
            deviceConfig["cifspassword"] = this->ui->passwordLineEdit->text();
    }

    QString srTypeStr = "nfs";
    if (this->m_selectedSRType == SRType::CIFS)
        srTypeStr = "smb";
    else if (this->m_selectedSRType == SRType::NFS_ISO || this->m_selectedSRType == SRType::CIFS_ISO)
        srTypeStr = "iso";

    QVariantList probeResult;
    QString probeError;
    bool probeOk = false;

    // Use SrProbeAction (Async.SR.probe path) for probeable storage types.
    if (srTypeStr == "nfs" || srTypeStr == "smb" || srTypeStr == "iso")
    {
        QSharedPointer<Host> coordinatorHost = this->m_connection->GetCache()->ResolveObject<Host>(masterRef);
        if (!coordinatorHost || !coordinatorHost->IsValid())
        {
            probeError = tr("Failed to resolve pool coordinator host.");
            probeOk = false;
        } else
        {
            auto* action = new SrProbeAction(this->m_connection,
                                             coordinatorHost.data(),
                                             srTypeStr,
                                             deviceConfig,
                                             QVariantMap(),
                                             this);

            ActionProgressDialog progressDialog(action, this);
            progressDialog.setWindowTitle(tr("Testing Storage Connection"));
            progressDialog.exec();

            probeOk = action->IsCompleted();
            if (probeOk)
                probeResult = action->discoveredSRs();
            else
                probeError = probeFailureText(action);
        }
    } else
    {
        probeOk = this->runProbeExtWithProgress(tr("Testing Storage Connection"),
                                                masterRef,
                                                deviceConfig,
                                                srTypeStr,
                                                probeResult,
                                                probeError);
    }

    if (probeOk)
    {
        this->m_foundSRs.clear();
        this->ui->existingSRsList->clear();

        if (probeResult.isEmpty())
        {
            setStatus(tr("Connection successful - No existing SRs found"), "green");
            this->updateNetworkReattachUI(false);
        } else
        {
            setStatus(tr("Connection successful - Found %1 existing SR(s)").arg(probeResult.size()), "green");
            this->updateNetworkReattachUI(true);

            for (const QVariant& srVar : probeResult)
            {
                QVariantMap srInfo = srVar.toMap();
                QString uuid = srInfo.value("uuid").toString();
                QString name = srInfo.value("name_label", tr("Unnamed SR")).toString();
                QString description = srInfo.value("name_description").toString();

                if (uuid.isEmpty())
                    continue;

                this->m_foundSRs[uuid] = name;
                QString displayText = description.isEmpty() ? name : QString("%1 - %2").arg(name, description);
                QListWidgetItem* item = new QListWidgetItem(displayText);
                item->setData(Qt::UserRole, uuid);
                this->ui->existingSRsList->addItem(item);
            }
        }
    } else
    {
        setStatus(tr("Connection failed: %1").arg(probeError), "red");
        this->updateNetworkReattachUI(false);
    }

    this->ui->testConnectionButton->setEnabled(true);
    this->onConfigurationChanged();
}

void NewSRWizard::fillLocalHosts()
{
    if (!this->m_connection || !this->m_connection->GetCache())
        return;

    QList<QSharedPointer<Host>> hosts = this->m_connection->GetCache()->GetAll<Host>(XenObjectType::Host);
    std::sort(hosts.begin(), hosts.end(), [](const QSharedPointer<Host>& a, const QSharedPointer<Host>& b) { return Misc::NaturalCompare(a->GetName(), b->GetName()) < 0; });
    for (const QSharedPointer<Host>& host : std::as_const(hosts))
    {
        // A server that is down can't create anything
        if (host->IsLive())
            this->ui->localHostComboBox->addItem(host->GetName(), host->OpaqueRef());
    }

    const QSharedPointer<Pool> pool = this->m_connection->GetCache()->GetPoolOfOne();
    this->ui->localHostComboBox->setCurrentIndex(qMax(0, this->ui->localHostComboBox->findData(pool ? pool->GetMasterHostRef() : QString())));
}

QSharedPointer<Host> NewSRWizard::selectedLocalHost() const
{
    return this->m_connection->GetCache()->ResolveObject<Host>(XenObjectType::Host, this->ui->localHostComboBox->currentData().toString());
}

void NewSRWizard::onCreateNewSRToggled(bool checked)
{
    this->clearPlannedProbeSelections();
    if (checked)
        this->ui->existingSRsList->clearSelection();
    this->onConfigurationChanged();
}

void NewSRWizard::onExistingSRSelected()
{
    this->clearPlannedProbeSelections();
    if (!this->ui->existingSRsList->selectedItems().isEmpty())
        this->ui->reattachExistingSRRadio->setChecked(true);
    this->onConfigurationChanged();
}

void NewSRWizard::onChapToggled(bool checked)
{
    this->clearPlannedProbeSelections();
    this->ui->iscsiChapUsernameLineEdit->setEnabled(checked);
    this->ui->iscsiChapPasswordLineEdit->setEnabled(checked);
    this->onConfigurationChanged();
}

bool NewSRWizard::runProbeExtWithProgress(const QString& title,
                                          const QString& masterRef,
                                          const QVariantMap& deviceConfig,
                                          const QString& srType,
                                          QVariantList& probeResult,
                                          QString& errorMessage)
{
    probeResult.clear();
    errorMessage.clear();

    QSharedPointer<QVariantList> result(new QVariantList());
    QSharedPointer<QString> probeError(new QString());

    auto* action = new DelegatedAsyncOperation(
        this->m_connection,
        title,
        tr("Scanning storage..."),
        true,
        [masterRef, deviceConfig, srType, result, probeError](DelegatedAsyncOperation* op)
        {
            try
            {
                *result = XenAPI::SR::probe_ext(op->GetSession(),
                                                masterRef,
                                                deviceConfig,
                                                srType,
                                                QVariantMap());
            } catch (const std::exception& ex)
            {
                *probeError = QString::fromUtf8(ex.what());
                throw std::runtime_error(probeError->toStdString());
            }
        },
        this);
    action->AddApiMethodToRoleCheck("SR.probe_ext");

    ActionProgressDialog progressDialog(action, this);
    progressDialog.setWindowTitle(title);
    progressDialog.exec();

    if (!action->IsCompleted())
    {
        errorMessage = probeError->isEmpty() ? probeFailureText(action) : *probeError;
        return false;
    }

    probeResult = *result;
    return true;
}

bool NewSRWizard::runSrProbeWithProgress(const QString& title,
                                         const QString& masterRef,
                                         const QVariantMap& deviceConfig,
                                         const QString& srType,
                                         QVariantList& probeResult)
{
    probeResult.clear();

    QSharedPointer<Host> coordinatorHost = this->m_connection->GetCache()->ResolveObject<Host>(masterRef);
    if (!coordinatorHost || !coordinatorHost->IsValid())
    {
        QMessageBox::critical(this, tr("Probe Failed"), tr("Failed to resolve pool coordinator host."));
        return false;
    }

    auto* action = new SrProbeAction(this->m_connection,
                                     coordinatorHost.data(),
                                     srType,
                                     deviceConfig,
                                     QVariantMap(),
                                     this);

    ActionProgressDialog progressDialog(action, this);
    progressDialog.setWindowTitle(title);
    progressDialog.exec();

    if (!action->IsCompleted())
        return false; // The progress dialog has shown the error

    probeResult = action->discoveredSRs();
    return true;
}

void NewSRWizard::onIscsiTargetChanged()
{
    // What was found belongs to the old target
    this->resetIscsiIqns(tr("Click 'Scan Target' to discover IQNs"));
    this->onConfigurationChanged();
}

bool NewSRWizard::readIscsiTarget(IscsiTarget& target)
{
    if (!IscsiTarget::Parse(this->ui->iscsiTargetLineEdit->text(), target.host, target.port))
    {
        QMessageBox::warning(this, tr("Invalid Target"), tr("Please enter an iSCSI target address."));
        return false;
    }

    if (this->ui->iscsiChapCheckBox->isChecked())
    {
        target.chapUsername = this->ui->iscsiChapUsernameLineEdit->text().trimmed();
        target.chapPassword = this->ui->iscsiChapPasswordLineEdit->text();
        if (target.chapUsername.isEmpty())
        {
            QMessageBox::warning(this, tr("Invalid CHAP"), tr("Please enter a CHAP username or disable CHAP authentication."));
            return false;
        }
    }
    return true;
}

void NewSRWizard::onScanISCSITarget()
{
    this->clearPlannedProbeSelections();
    IscsiTarget target;
    if (!this->readIscsiTarget(target))
        return;

    this->resetIscsiIqns(tr("Scanning..."));
    this->onConfigurationChanged();

    auto* action = new IscsiPopulateIqnsAction(this->m_connection, target, this->getSelectedBlockSrType());
    action->setParent(this);
    ActionProgressDialog progressDialog(action, this);
    progressDialog.setWindowTitle(tr("Scanning iSCSI Target"));
    progressDialog.exec();

    if (!action->IsCompleted())
    {
        this->resetIscsiIqns(tr("Scan failed"));
        return;
    }

    {
        // The LUNs are scanned once the list is complete
        const QSignalBlocker blocker(this->ui->iscsiIqnComboBox);
        this->m_discoveredIqns = action->GetIqns();
        this->ui->iscsiIqnComboBox->clear();
        this->ui->iscsiIqnComboBox->addItem(tr("Select target IQN"));
        for (int i = 0; i < this->m_discoveredIqns.size(); ++i)
        {
            const IscsiIqnInfo& iqn = this->m_discoveredIqns.at(i);
            this->ui->iscsiIqnComboBox->addItem(QString("%1 (%2:%3)").arg(iqn.targetIQN, iqn.ipAddress).arg(iqn.port), i);
        }
        this->ui->iscsiIqnComboBox->setEnabled(true);
    }

    if (this->m_discoveredIqns.size() == 1)
        this->ui->iscsiIqnComboBox->setCurrentIndex(1);
}

void NewSRWizard::onISCSIIqnSelected(int)
{
    this->resetIscsiLuns(tr("Select an IQN first"));
    this->onConfigurationChanged();
    if (this->selectedIscsiIqn())
        this->scanIscsiLuns();
}

void NewSRWizard::scanIscsiLuns()
{
    IscsiTarget target;
    if (!this->readIscsiTarget(target))
    {
        this->ui->iscsiIqnComboBox->setCurrentIndex(0);
        return;
    }

    // The IQN can be at another address than the scanned one (C# getIscsiHost)
    const IscsiIqnInfo iqn = *this->selectedIscsiIqn();
    target.host = iqn.ipAddress;
    target.port = iqn.port;

    this->resetIscsiLuns(tr("Scanning..."));
    auto* action = new IscsiPopulateLunsAction(this->m_connection, target, iqn.targetIQN, this->getSelectedBlockSrType());
    action->setParent(this);
    ActionProgressDialog progressDialog(action, this);
    progressDialog.setWindowTitle(tr("Scanning iSCSI LUNs"));
    progressDialog.exec();

    if (!action->IsCompleted())
    {
        // Selecting the IQN again is how to retry
        {
            const QSignalBlocker blocker(this->ui->iscsiIqnComboBox);
            this->ui->iscsiIqnComboBox->setCurrentIndex(0);
        }
        this->resetIscsiLuns(tr("Scan failed"));
        this->onConfigurationChanged();
        return;
    }

    {
        const QSignalBlocker blocker(this->ui->iscsiLunComboBox);
        this->m_discoveredLuns = action->GetLuns();
        this->ui->iscsiLunComboBox->clear();
        this->ui->iscsiLunComboBox->addItem(tr("Select target LUN"));
        for (int i = 0; i < this->m_discoveredLuns.size(); ++i)
        {
            const IscsiLunInfo& lun = this->m_discoveredLuns.at(i);
            QString text = lun.lunId >= 0 ? tr("LUN %1").arg(lun.lunId) : tr("LUN");
            if (!lun.serial.isEmpty())
                text += QString(": %1").arg(lun.serial);
            if (lun.size >= 0)
                text += QString(": %1").arg(Misc::FormatSize(lun.size));
            if (!lun.vendor.isEmpty())
                text += QString(" (%1)").arg(lun.vendor);
            this->ui->iscsiLunComboBox->addItem(text, i);
        }
        this->ui->iscsiLunComboBox->setEnabled(true);
    }

    if (this->m_discoveredLuns.size() == 1)
        this->ui->iscsiLunComboBox->setCurrentIndex(1);
}

void NewSRWizard::resetIscsiIqns(const QString& text)
{
    const QSignalBlocker blocker(this->ui->iscsiIqnComboBox);
    this->m_discoveredIqns.clear();
    this->ui->iscsiIqnComboBox->clear();
    this->ui->iscsiIqnComboBox->addItem(text);
    this->ui->iscsiIqnComboBox->setEnabled(false);
    this->resetIscsiLuns(tr("Select an IQN first"));
}

void NewSRWizard::resetIscsiLuns(const QString& text)
{
    const QSignalBlocker blocker(this->ui->iscsiLunComboBox);
    this->m_discoveredLuns.clear();
    this->ui->iscsiLunComboBox->clear();
    this->ui->iscsiLunComboBox->addItem(text);
    this->ui->iscsiLunComboBox->setEnabled(false);
}

const IscsiIqnInfo* NewSRWizard::selectedIscsiIqn() const
{
    const QVariant index = this->ui->iscsiIqnComboBox->currentData();
    return index.isValid() && index.toInt() < this->m_discoveredIqns.size() ? &this->m_discoveredIqns.at(index.toInt()) : nullptr;
}

const IscsiLunInfo* NewSRWizard::selectedIscsiLun() const
{
    const QVariant index = this->ui->iscsiLunComboBox->currentData();
    return index.isValid() && index.toInt() < this->m_discoveredLuns.size() ? &this->m_discoveredLuns.at(index.toInt()) : nullptr;
}

void NewSRWizard::onISCSILunSelected(int)
{
    this->clearPlannedProbeSelections();
    this->onConfigurationChanged();
}

void NewSRWizard::onScanFibreDevices()
{
    this->clearPlannedProbeSelections();
    this->ui->scanFibreButton->setEnabled(false);
    this->ui->scanFibreButton->setText(tr("Scanning..."));
    this->ui->fibreStatusLabel->setVisible(false);

    if (!this->m_connection || !this->m_connection->GetSession() || !this->m_connection->GetCache())
    {
        this->ui->fibreStatusLabel->setText(tr("Scan failed: Not connected to XenServer"));
        this->ui->fibreStatusLabel->setStyleSheet("QLabel { color: red; }");
        this->ui->fibreStatusLabel->setVisible(true);
        this->ui->scanFibreButton->setEnabled(true);
        this->ui->scanFibreButton->setText(tr("Scan for Devices"));
        return;
    }

    QList<QVariantMap> pools = this->m_connection->GetCache()->GetAllData("pool");
    if (pools.isEmpty())
    {
        this->ui->fibreStatusLabel->setText(tr("Scan failed: No pool found"));
        this->ui->fibreStatusLabel->setStyleSheet("QLabel { color: red; }");
        this->ui->fibreStatusLabel->setVisible(true);
        this->ui->scanFibreButton->setEnabled(true);
        this->ui->scanFibreButton->setText(tr("Scan for Devices"));
        return;
    }

    const QString masterRef = pools.first().value("master").toString();
    const QString srTypeStr = (this->m_selectedSRType == SRType::HBA) ? this->getSelectedBlockSrType() : "lvmofcoe";
    const bool useProbeExt = (srTypeStr == "gfs2");

    QVariantMap deviceConfig;
    if (useProbeExt)
    {
        deviceConfig["provider"] = (this->m_selectedSRType == SRType::FCoE) ? "fcoe" : "hba";
    }

    QSharedPointer<QVariantList> probeExtResult(new QVariantList());
    QSharedPointer<QString> probeXmlResult(new QString());
    QSharedPointer<QString> probeError(new QString());

    auto* action = new DelegatedAsyncOperation(
        this->m_connection,
        tr("Scanning Fibre Channel devices"),
        tr("Scanning storage devices..."),
        true,
        [masterRef, srTypeStr, useProbeExt, deviceConfig, probeExtResult, probeXmlResult, probeError](DelegatedAsyncOperation* op)
        {
            try
            {
                if (useProbeExt)
                {
                    *probeExtResult = XenAPI::SR::probe_ext(op->GetSession(),
                                                            masterRef,
                                                            deviceConfig,
                                                            srTypeStr,
                                                            QVariantMap());
                } else
                {
                    try
                    {
                        *probeXmlResult = XenAPI::SR::probe(op->GetSession(),
                                                            masterRef,
                                                            QVariantMap(),
                                                            srTypeStr,
                                                            QVariantMap());
                    } catch (const std::exception& ex)
                    {
                        const QString err = QString::fromUtf8(ex.what());
                        QString extractedXml;
                        if (extractProbeXmlFromFailure(err, extractedXml))
                        {
                            *probeXmlResult = extractedXml;
                        } else
                        {
                            throw;
                        }
                    }
                }
            } catch (const std::exception& ex)
            {
                *probeError = QString::fromUtf8(ex.what());
                throw std::runtime_error(probeError->toStdString());
            }
        },
        this);
    action->AddApiMethodToRoleCheck(useProbeExt ? "SR.probe_ext" : "SR.probe");

    ActionProgressDialog progressDialog(action, this);
    progressDialog.setWindowTitle(tr("Scanning for Devices"));
    progressDialog.exec();

    if (!action->IsCompleted())
    {
        const QString err = probeError->isEmpty() ? probeFailureText(action) : *probeError;
        this->ui->fibreStatusLabel->setText(tr("Scan failed: %1").arg(err));
        this->ui->fibreStatusLabel->setStyleSheet("QLabel { color: red; }");
        this->ui->fibreStatusLabel->setVisible(true);
        this->ui->selectAllFibreButton->setEnabled(false);
        this->ui->clearAllFibreButton->setEnabled(false);
        this->m_discoveredFibreDevices.clear();
        this->ui->fibreDevicesList->clear();
    } else
    {
        this->m_discoveredFibreDevices.clear();
        this->ui->fibreDevicesList->clear();

        auto addDeviceToUi = [this](const FibreChannelDevice& device)
        {
            if (device.scsiId.isEmpty() && device.path.isEmpty())
                return;

            this->m_discoveredFibreDevices.append(device);

            QString displayText = QString("%1 %2").arg(device.vendor, device.serial);
            if (device.size > 0)
                displayText += QString(" (%1 GB)").arg(device.size / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
            displayText += QString(" - %1").arg(!device.scsiId.isEmpty() ? device.scsiId : device.path);

            QListWidgetItem* item = new QListWidgetItem(displayText);
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(Qt::Unchecked);
            this->ui->fibreDevicesList->addItem(item);
        };

        if (useProbeExt)
        {
            for (const QVariant& resultVar : *probeExtResult)
            {
                QVariantMap result = resultVar.toMap();
                QVariantMap config = result.value("configuration").toMap();
                const QVariantMap extra = result.value("extra_info").toMap();
                for (auto it = extra.constBegin(); it != extra.constEnd(); ++it)
                    config.insert(it.key(), it.value());

                FibreChannelDevice device;
                device.scsiId = config.value("SCSIid", config.value("scsiid")).toString();
                device.vendor = config.value("vendor").toString();
                device.serial = config.value("serial").toString();
                device.path = config.value("path").toString();
                device.adapter = config.value("adapter").toString();
                device.channel = config.value("channel").toString();
                device.id = config.value("id").toString();
                device.lun = config.value("lun").toString();
                device.nameLabel = config.value("name_label").toString();
                device.nameDescription = config.value("name_description").toString();
                device.eth = config.value("eth").toString();
                device.poolMetadataDetected = config.value("pool_metadata_detected", false).toBool();
                device.existingSrUuid = result.value("sr").toMap().value("uuid").toString();
                device.existingSrConfiguration = config;

                QString sizeStr = config.value("size").toString().trimmed().toLower();
                device.size = config.value("size").toLongLong();
                if (!sizeStr.isEmpty())
                {
                    bool ok = false;
                    qint64 sizeVal = sizeStr.toLongLong(&ok);
                    if (!ok)
                    {
                        if (sizeStr.endsWith("kb"))
                            sizeVal = sizeStr.left(sizeStr.size() - 2).toLongLong(&ok) * 1024LL;
                        else if (sizeStr.endsWith("mb"))
                            sizeVal = sizeStr.left(sizeStr.size() - 2).toLongLong(&ok) * 1024LL * 1024LL;
                        else if (sizeStr.endsWith("gb"))
                            sizeVal = sizeStr.left(sizeStr.size() - 2).toLongLong(&ok) * 1024LL * 1024LL * 1024LL;
                    }
                    if (ok)
                        device.size = sizeVal;
                }

                addDeviceToUi(device);
            }
        } else
        {
            QXmlStreamReader reader(*probeXmlResult);
            while (!reader.atEnd())
            {
                reader.readNext();
                if (!reader.isStartElement() || reader.name().toString() != "BlockDevice")
                    continue;

                FibreChannelDevice device;
                while (!(reader.isEndElement() && reader.name().toString() == "BlockDevice") && !reader.atEnd())
                {
                    reader.readNext();
                    if (!reader.isStartElement())
                        continue;

                    const QString key = reader.name().toString().toLower();
                    const QString value = reader.readElementText().trimmed();
                    if (key == "vendor") device.vendor = value;
                    else if (key == "serial") device.serial = value;
                    else if (key == "path") device.path = value;
                    else if (key == "adapter") device.adapter = value;
                    else if (key == "channel") device.channel = value;
                    else if (key == "id") device.id = value;
                    else if (key == "lun") device.lun = value;
                    else if (key == "name_label") device.nameLabel = value;
                    else if (key == "name_description") device.nameDescription = value;
                    else if (key == "eth") device.eth = value;
                    else if (key == "pool_metadata_detected") device.poolMetadataDetected = (value.toLower() == "true");
                    else if (key == "scsiid") device.scsiId = value;
                    else if (key == "size")
                    {
                        bool ok = false;
                        qint64 sizeVal = value.toLongLong(&ok);
                        QString lower = value.toLower();
                        if (!ok)
                        {
                            if (lower.endsWith("kb"))
                                sizeVal = lower.left(lower.size() - 2).toLongLong(&ok) * 1024LL;
                            else if (lower.endsWith("mb"))
                                sizeVal = lower.left(lower.size() - 2).toLongLong(&ok) * 1024LL * 1024LL;
                            else if (lower.endsWith("gb"))
                                sizeVal = lower.left(lower.size() - 2).toLongLong(&ok) * 1024LL * 1024LL * 1024LL;
                        }
                        if (ok)
                            device.size = sizeVal;
                    }
                }

                addDeviceToUi(device);
            }
        }

        if (this->m_discoveredFibreDevices.isEmpty())
        {
            this->ui->fibreStatusLabel->setText(tr("No Fibre Channel devices found."));
            this->ui->fibreStatusLabel->setStyleSheet("QLabel { color: orange; }");
            this->ui->fibreStatusLabel->setVisible(true);
            this->ui->selectAllFibreButton->setEnabled(false);
            this->ui->clearAllFibreButton->setEnabled(false);
            QMessageBox::information(this, tr("No Devices Found"),
                                     tr("No Fibre Channel devices were detected.\n\n"
                                        "Please verify that the HBAs are installed and connected."));
        } else
        {
            const int found = this->m_discoveredFibreDevices.size();
            this->ui->fibreStatusLabel->setText(this->m_forceReattach ? tr("Found %n device(s). Select the one that contains the SR.", "", found)
                                                                      : tr("Found %n device(s). Select devices to create SRs.", "", found));
            this->ui->fibreStatusLabel->setStyleSheet("QLabel { color: green; }");
            this->ui->fibreStatusLabel->setVisible(true);
            this->ui->selectAllFibreButton->setEnabled(true);
            this->ui->clearAllFibreButton->setEnabled(true);
        }
    }

    this->ui->scanFibreButton->setEnabled(true);
    this->ui->scanFibreButton->setText(tr("Scan for Devices"));
    this->onConfigurationChanged();
}

void NewSRWizard::onFibreDeviceSelectionChanged()
{
    this->clearPlannedProbeSelections();
    this->onConfigurationChanged();
}

void NewSRWizard::onSelectAllFibreDevices()
{
    for (int i = 0; i < this->ui->fibreDevicesList->count(); ++i)
    {
        QListWidgetItem* item = this->ui->fibreDevicesList->item(i);
        if (item)
            item->setCheckState(Qt::Checked);
    }
    this->onConfigurationChanged();
}

void NewSRWizard::onClearAllFibreDevices()
{
    for (int i = 0; i < this->ui->fibreDevicesList->count(); ++i)
    {
        QListWidgetItem* item = this->ui->fibreDevicesList->item(i);
        if (item)
            item->setCheckState(Qt::Unchecked);
    }
    this->onConfigurationChanged();
}

QList<NewSRWizard::FibreChannelDevice> NewSRWizard::getSelectedFibreDevices() const
{
    QList<FibreChannelDevice> devices;
    for (int i = 0; i < this->ui->fibreDevicesList->count() && i < this->m_discoveredFibreDevices.size(); ++i)
    {
        QListWidgetItem* item = this->ui->fibreDevicesList->item(i);
        if (item && item->checkState() == Qt::Checked)
            devices.append(this->m_discoveredFibreDevices[i]);
    }
    return devices;
}

QString NewSRWizard::getSelectedBlockSrType() const
{
    if (this->m_selectedSRType != SRType::iSCSI && this->m_selectedSRType != SRType::HBA)
        return this->getSRTypeString();

    if (this->m_gfs2ProvisioningRadio && this->m_gfs2ProvisioningRadio->isChecked())
        return "gfs2";

    return this->m_selectedSRType == SRType::iSCSI ? "lvmoiscsi" : "lvmohba";
}

QString NewSRWizard::getAlternativeBlockSrType(const QString& srType) const
{
    if (srType == "gfs2")
    {
        if (this->m_selectedSRType == SRType::iSCSI)
            return "lvmoiscsi";
        if (this->m_selectedSRType == SRType::HBA)
            return "lvmohba";
    } else if (srType == "lvmoiscsi" || srType == "lvmohba")
    {
        return "gfs2";
    }

    return QString();
}

bool NewSRWizard::isGfs2Available() const
{
    const QList<QSharedPointer<SM>> managers = this->m_connection->GetCache()->GetAll<SM>(XenObjectType::SM);
    for (const QSharedPointer<SM>& manager : managers)
    {
        if (manager && manager->IsValid() && manager->Type().toLower() == "gfs2")
            return true;
    }
    return false;
}

QVariantMap NewSRWizard::getProbeConfig(const QVariantMap& deviceConfig, const QString& srType) const
{
    QVariantMap config = deviceConfig;
    if (srType != "gfs2")
        return config;

    if (this->m_selectedSRType == SRType::iSCSI)
        config["provider"] = "iscsi";
    else
        config["provider"] = (this->m_selectedSRType == SRType::FCoE) ? "fcoe" : "hba";
    return config;
}

QVariantMap NewSRWizard::normalizeProbeConfig(const QVariantMap& config)
{
    QVariantMap normalized = config;
    if (normalized.contains("scsiid") && !normalized.contains("SCSIid"))
        normalized["SCSIid"] = normalized.value("scsiid");
    if (normalized.contains("targetiqn") && !normalized.contains("targetIQN"))
        normalized["targetIQN"] = normalized.value("targetiqn");
    return normalized;
}

void NewSRWizard::clearPlannedProbeSelections()
{
    this->m_selectedSRUuid.clear();
    this->m_iscsiProbeSelectedConfig.clear();
    this->m_plannedFibreDevices.clear();
    this->m_hasPlannedFibreDevices = false;
    this->m_hasEvaluatedProbeDecisions = false;
}

bool NewSRWizard::probeForExistingSrs(const QVariantMap& deviceConfig, QString& usedSrType, QList<QVariantMap>& matches)
{
    matches.clear();

    if (!this->m_connection || !this->m_connection->GetCache())
    {
        QMessageBox::critical(this, tr("Probe Failed"), tr("Not connected to XenServer."));
        return false;
    }

    const QList<QVariantMap> pools = this->m_connection->GetCache()->GetAllData("pool");
    if (pools.isEmpty())
    {
        QMessageBox::critical(this, tr("Probe Failed"), tr("No pool found."));
        return false;
    }

    const QString masterRef = pools.first().value("master").toString();
    usedSrType = this->getSelectedBlockSrType();

    QVariantList probeResult;
    if (!this->runSrProbeWithProgress(tr("Probing Storage"),
                                      masterRef,
                                      this->getProbeConfig(deviceConfig, usedSrType),
                                      usedSrType,
                                      probeResult))
        return false;

    for (const QVariant& probeEntry : probeResult)
    {
        const QVariantMap map = probeEntry.toMap();
        if (!map.value("uuid").toString().isEmpty())
            matches.append(map);
    }

    if (!matches.isEmpty())
        return true;

    const QString altType = this->getAlternativeBlockSrType(usedSrType);
    if (altType.isEmpty() || this->m_selectedSRType == SRType::FCoE)
        return true;
    // C# goes by the licence. Without the driver the probe can only fail, and no LUN could be used
    if (altType == "gfs2" && !this->isGfs2Available())
        return true;

    QVariantList altProbeResult;
    if (!this->runSrProbeWithProgress(tr("Probing Storage"),
                                      masterRef,
                                      this->getProbeConfig(deviceConfig, altType),
                                      altType,
                                      altProbeResult))
        return false; // Nobody knows what is on the LUN, so it must not count as empty

    for (const QVariant& probeEntry : altProbeResult)
    {
        const QVariantMap map = probeEntry.toMap();
        if (!map.value("uuid").toString().isEmpty())
            matches.append(map);
    }

    if (!matches.isEmpty())
        usedSrType = altType;

    return true;
}

bool NewSRWizard::isSrUuidInAnyConnectedPool(const QString& srUuid, XenConnection** outConnection, QString* outName) const
{
    if (outConnection)
        *outConnection = nullptr;
    if (outName)
        outName->clear();

    if (srUuid.isEmpty())
        return false;

    Xen::ConnectionsManager* manager = Xen::ConnectionsManager::instance();
    if (!manager)
        return false;

    // Several pools may know the SR. One where it is attached goes first (C# SrWizardHelpers.SrInUse)
    bool found = false;
    const QList<XenConnection*> connections = manager->GetAllConnections();
    for (XenConnection* connection : connections)
    {
        if (!connection || !connection->GetCache())
            continue;

        const QList<QVariantMap> srs = connection->GetCache()->GetAllData("sr");
        for (const QVariantMap& srData : srs)
        {
            const bool attached = !srData.value("PBDs").toList().isEmpty();
            if (srData.value("uuid").toString() != srUuid || (found && !attached))
                continue;

            if (outConnection)
                *outConnection = connection;
            if (outName)
                *outName = srData.value("name_label").toString();
            if (attached)
                return true;
            found = true;
        }
    }

    return found;
}

NewSRWizard::ExistingSrDecision NewSRWizard::askExistingSrDecision(const QString& title,
                                                                   const QString& details,
                                                                   bool foundExisting,
                                                                   bool allowFormat,
                                                                   bool showRepeatCheckbox,
                                                                   bool& repeatForRemaining) const
{
    QMessageBox msgBox(const_cast<NewSRWizard*>(this));
    msgBox.setWindowTitle(title);
    msgBox.setIcon(QMessageBox::Warning);
    msgBox.setText(foundExisting ? tr("A storage repository already exists on this device.")
                                 : tr("No storage repository was found on this device."));
    msgBox.setInformativeText(details);

    QPushButton* reattachButton = nullptr;
    if (foundExisting)
        reattachButton = msgBox.addButton(tr("Reattach"), QMessageBox::AcceptRole);
    QPushButton* formatButton = nullptr;
    if (allowFormat)
        formatButton = msgBox.addButton(tr("Format"), QMessageBox::DestructiveRole);
    QPushButton* cancelButton = msgBox.addButton(QMessageBox::Cancel);
    msgBox.setDefaultButton(cancelButton);

    QCheckBox repeatBox(tr("Apply to remaining devices"), &msgBox);
    if (showRepeatCheckbox)
        msgBox.setCheckBox(&repeatBox);

    msgBox.exec();
    repeatForRemaining = showRepeatCheckbox && repeatBox.isChecked();

    if (msgBox.clickedButton() == reattachButton)
        return ExistingSrDecision::Reattach;
    if (msgBox.clickedButton() == formatButton)
        return ExistingSrDecision::Format;
    return ExistingSrDecision::Cancel;
}

bool NewSRWizard::evaluateIscsiProbeDecision()
{
    if (this->m_hasEvaluatedProbeDecisions && this->m_selectedSRType == SRType::iSCSI)
        return true;

    this->collectConfiguration();
    const QVariantMap deviceConfig = this->getDeviceConfig();
    QString usedSrType;
    QList<QVariantMap> matches;
    if (!this->probeForExistingSrs(deviceConfig, usedSrType, matches))
        return false;

    // An SR that is reattached keeps its type (C# ExamineIscsiProbeResults), a new one gets the type that was asked for
    const auto selectFoundType = [this, &usedSrType]()
    {
        QSignalBlocker blockStd(this->m_standardProvisioningRadio);
        QSignalBlocker blockGfs2(this->m_gfs2ProvisioningRadio);
        if (usedSrType == "gfs2")
            this->m_gfs2ProvisioningRadio->setChecked(true);
        else
            this->m_standardProvisioningRadio->setChecked(true);
    };

    if (this->m_forceReattach && this->m_srToReattach)
    {
        const QString expectedUuid = this->m_srToReattach->GetUUID();
        for (const QVariantMap& match : matches)
        {
            if (match.value("uuid").toString() == expectedUuid)
            {
                this->m_selectedSRUuid = expectedUuid;
                this->m_iscsiProbeSelectedConfig = normalizeProbeConfig(match.value("configuration").toMap());
                selectFoundType();
                this->m_hasEvaluatedProbeDecisions = true;
                return true;
            }
        }

        QMessageBox::warning(this,
                             tr("Incorrect LUN"),
                             tr("The selected LUN does not contain the expected SR '%1'.")
                                 .arg(this->m_srToReattach->GetName()));
        return false;
    }

    if (matches.isEmpty())
    {
        bool repeat = false;
        const ExistingSrDecision choice = this->askExistingSrDecision(
            tr("No Existing SR"),
            tr("The selected LUN does not contain an existing SR.\n\nContinuing will format this LUN and create a new SR."),
            false,
            true,
            false,
            repeat);
        if (choice != ExistingSrDecision::Format)
            return false;

        this->m_selectedSRUuid.clear();
        this->m_iscsiProbeSelectedConfig.clear();
        this->m_hasEvaluatedProbeDecisions = true;
        return true;
    }

    const QVariantMap existing = matches.first();
    const QString existingUuid = existing.value("uuid").toString();
    const QVariantMap existingConfig = normalizeProbeConfig(existing.value("configuration").toMap());

    XenConnection* usedByConnection = nullptr;
    QString usedByName;
    const bool inUseAnywhere = this->isSrUuidInAnyConnectedPool(existingUuid, &usedByConnection, &usedByName);
    const bool inCurrentConnection = inUseAnywhere && usedByConnection == this->m_connection;
    const bool inOtherConnection = inUseAnywhere && usedByConnection && usedByConnection != this->m_connection;

    if (inCurrentConnection)
    {
        QMessageBox::warning(this,
                             tr("LUN Already In Use"),
                             tr("The selected LUN already belongs to SR '%1' on this pool.\nChoose another LUN.")
                                 .arg(usedByName.isEmpty() ? existingUuid : usedByName));
        return false;
    }

    const QString details = inOtherConnection
                                ? tr("SR UUID: %1\nThis SR appears to be attached on another connected pool.\nYou can only reattach it.")
                                      .arg(existingUuid)
                                : tr("SR UUID: %1\nChoose whether to reattach the existing SR or format the LUN to create a new one.")
                                      .arg(existingUuid);
    bool repeat = false;
    const ExistingSrDecision choice = this->askExistingSrDecision(tr("Existing SR Found"),
                                                                   details,
                                                                   true,
                                                                   !inOtherConnection,
                                                                   false,
                                                                   repeat);
    if (choice == ExistingSrDecision::Cancel)
        return false;

    if (choice == ExistingSrDecision::Reattach)
    {
        this->m_selectedSRUuid = existingUuid;
        this->m_iscsiProbeSelectedConfig = existingConfig;
        selectFoundType();
    } else
    {
        this->m_selectedSRUuid.clear();
        this->m_iscsiProbeSelectedConfig.clear();
    }

    this->m_hasEvaluatedProbeDecisions = true;
    return true;
}

bool NewSRWizard::evaluateFibreProbeDecision()
{
    QList<FibreChannelDevice> selectedDevices = this->getSelectedFibreDevices();
    if (selectedDevices.isEmpty())
        return false;

    QList<FibreChannelDevice> existingCandidates;
    QList<FibreChannelDevice> emptyCandidates;

    for (FibreChannelDevice device : selectedDevices)
    {
        QVariantMap probeConfig;
        probeConfig["SCSIid"] = device.scsiId;
        if (this->m_selectedSRType == SRType::FCoE)
            probeConfig["path"] = device.path;

        QString usedType;
        QList<QVariantMap> matches;
        if (!this->probeForExistingSrs(probeConfig, usedType, matches))
            return false;

        if (!matches.isEmpty())
        {
            const QVariantMap existing = matches.first();
            device.existingSrUuid = existing.value("uuid").toString();
            device.existingSrConfiguration = this->getProbeConfig(probeConfig, usedType);
            const QVariantMap foundConfiguration = normalizeProbeConfig(existing.value("configuration").toMap());
            for (auto it = foundConfiguration.constBegin(); it != foundConfiguration.constEnd(); ++it)
                device.existingSrConfiguration.insert(it.key(), it.value());
            device.srType = usedType;
            existingCandidates.append(device);
        } else
        {
            device.existingSrUuid.clear();
            device.existingSrConfiguration.clear();
            device.srType = this->getSelectedBlockSrType();
            emptyCandidates.append(device);
        }
    }

    // C# LVMoHBA.PageLeaveCore: an SR is only attached to its own LUN, and nothing is ever formatted
    if (this->m_forceReattach && this->m_srToReattach)
    {
        for (const FibreChannelDevice& device : existingCandidates)
        {
            if (device.existingSrUuid != this->m_srToReattach->GetUUID())
                continue;

            this->m_plannedFibreDevices = {device};
            this->m_hasPlannedFibreDevices = true;
            this->m_hasEvaluatedProbeDecisions = true;
            return true;
        }

        QMessageBox::warning(this,
                             tr("Incorrect LUN"),
                             tr("The selected LUN does not contain the expected SR '%1'.")
                                 .arg(this->m_srToReattach->GetName()));
        return false;
    }

    QList<FibreChannelDevice> finalPlans;
    bool repeat = false;
    ExistingSrDecision repeatedChoice = ExistingSrDecision::Cancel;

    for (int i = 0; i < existingCandidates.size(); ++i)
    {
        FibreChannelDevice device = existingCandidates.at(i);
        XenConnection* usedByConnection = nullptr;
        QString usedByName;
        const bool inUseAnywhere = this->isSrUuidInAnyConnectedPool(device.existingSrUuid, &usedByConnection, &usedByName);
        const bool inCurrentConnection = inUseAnywhere && usedByConnection == this->m_connection;
        const bool inOtherConnection = inUseAnywhere && usedByConnection && usedByConnection != this->m_connection;

        if (inCurrentConnection)
        {
            QMessageBox::warning(this,
                                 tr("Device Already In Use"),
                                 tr("Device %1 is already used by SR '%2' on this pool.")
                                     .arg(device.scsiId, usedByName.isEmpty() ? device.existingSrUuid : usedByName));
            return false;
        }

        ExistingSrDecision decision = repeatedChoice;
        if (!repeat)
        {
            const QString details =
                inOtherConnection
                    ? tr("Device: %1\nExisting SR UUID: %2\nThis SR is attached on another connected pool.\nYou can only reattach it.")
                          .arg(device.scsiId, device.existingSrUuid)
                    : tr("Device: %1\nExisting SR UUID: %2\nChoose reattach or format.")
                          .arg(device.scsiId, device.existingSrUuid);
            decision = this->askExistingSrDecision(tr("Existing SR Found"),
                                                   details,
                                                   true,
                                                   !inOtherConnection,
                                                   (i + 1) < existingCandidates.size(),
                                                   repeat);
            repeatedChoice = decision;
        }

        if (decision == ExistingSrDecision::Cancel)
            return false;

        if (decision == ExistingSrDecision::Format)
        {
            device.existingSrUuid.clear();
            device.existingSrConfiguration.clear();
            device.srType = this->getSelectedBlockSrType();
        }
        finalPlans.append(device);
    }

    repeat = false;
    repeatedChoice = ExistingSrDecision::Cancel;
    for (int i = 0; i < emptyCandidates.size(); ++i)
    {
        FibreChannelDevice device = emptyCandidates.at(i);
        ExistingSrDecision decision = repeatedChoice;
        if (!repeat)
        {
            const QString details =
                tr("Device: %1\nNo existing SR was found.\nFormatting will create a new SR on this LUN.")
                    .arg(device.scsiId);
            decision = this->askExistingSrDecision(tr("No Existing SR"),
                                                   details,
                                                   false,
                                                   true,
                                                   (i + 1) < emptyCandidates.size(),
                                                   repeat);
            repeatedChoice = decision;
        }

        if (decision != ExistingSrDecision::Format)
            return false;

        finalPlans.append(device);
    }

    this->m_plannedFibreDevices = finalPlans;
    this->m_hasPlannedFibreDevices = true;
    this->m_hasEvaluatedProbeDecisions = true;
    return !this->m_plannedFibreDevices.isEmpty();
}

QList<NewSRWizard::PlannedAction> NewSRWizard::buildPlannedActions(const QSharedPointer<Host>& host, QString& error) const
{
    QList<PlannedAction> plans;
    error.clear();

    if (!host)
    {
        error = tr("The server is not available.");
        return plans;
    }

    const QString defaultType = this->getSRTypeString();
    const QString defaultContentType = this->getContentType();
    const QVariantMap defaultDeviceConfig = this->getDeviceConfig();
    const QVariantMap defaultSmConfig = this->getSMConfig();

    auto appendPlan = [&](const QString& srUuid, const QVariantMap& deviceConfig, const QVariantMap& smConfig, const QString& forcedType = QString())
    {
        PlannedAction plan;
        plan.host = host;
        plan.srName = this->m_srName;
        plan.srDescription = this->m_srDescription;
        plan.srType = forcedType.isEmpty() ? defaultType : forcedType;
        plan.contentType = defaultContentType;
        plan.deviceConfig = deviceConfig;
        plan.smConfig = smConfig;
        plan.srUuid = srUuid;

        if (srUuid.isEmpty())
        {
            plan.mode = ActionMode::Create;
        } else if (this->shouldUseIntroduce(srUuid))
        {
            plan.mode = ActionMode::Introduce;
        } else
        {
            plan.mode = ActionMode::Reattach;
            if (this->m_srToReattach && this->m_srToReattach->GetUUID() == srUuid)
            {
                plan.srToReattach = this->m_srToReattach;
            } else
            {
                const QString srRef = this->getExistingSRRefByUuid(srUuid);
                if (!srRef.isEmpty())
                {
                    plan.srToReattach = QSharedPointer<SR>(new SR(this->m_connection, srRef, const_cast<NewSRWizard*>(this)));
                }
            }
        }

        plans.append(plan);
    };

    if (this->m_selectedSRType == SRType::HBA || this->m_selectedSRType == SRType::FCoE)
    {
        const QList<FibreChannelDevice> selectedDevices =
            this->m_hasPlannedFibreDevices ? this->m_plannedFibreDevices : this->getSelectedFibreDevices();
        if (selectedDevices.isEmpty())
        {
            error = tr("Select at least one Fibre Channel device.");
            return plans;
        }

        for (const FibreChannelDevice& device : selectedDevices)
        {
            QVariantMap deviceConfig;
            deviceConfig["SCSIid"] = device.scsiId;
            if (this->m_selectedSRType == SRType::FCoE)
            {
                deviceConfig["path"] = device.path;
            }
            const QString srType = device.srType.isEmpty() ? defaultType : device.srType;
            deviceConfig = this->getProbeConfig(deviceConfig, srType);

            // If probe found an existing SR on this LUN, prefer its device config/uuid.
            const QString existingUuid = device.existingSrUuid.trimmed();
            if (!device.existingSrConfiguration.isEmpty())
                deviceConfig = device.existingSrConfiguration;
            if (deviceConfig.isEmpty())
            {
                deviceConfig["SCSIid"] = device.scsiId;
                if (this->m_selectedSRType == SRType::FCoE)
                    deviceConfig["path"] = device.path;
            }

            appendPlan(existingUuid, deviceConfig, defaultSmConfig, srType);
            if (!device.srName.isEmpty())
                plans.last().srName = device.srName;
        }

        return plans;
    }

    if (this->m_selectedSRType == SRType::iSCSI)
    {
        // Creating an SR erases the LUN, so never do that without the user's answer to what is on it
        if (!this->m_hasEvaluatedProbeDecisions)
        {
            error = tr("The LUN has to be checked for an existing storage repository first. Go back to the previous page and try again.");
            return plans;
        }
        appendPlan(this->m_selectedSRUuid, this->getProbeConfig(defaultDeviceConfig, defaultType), defaultSmConfig);
    } else if (!this->m_selectedSRUuid.isEmpty())
    {
        appendPlan(this->m_selectedSRUuid, defaultDeviceConfig, defaultSmConfig);
    } else
    {
        appendPlan(QString(), defaultDeviceConfig, defaultSmConfig);
    }

    return plans;
}

AsyncOperation* NewSRWizard::createActionFromPlan(const PlannedAction& plan) const
{
    switch (plan.mode)
    {
        case ActionMode::Create:
            return new SrCreateAction(this->m_connection,
                                      plan.host,
                                      plan.srName,
                                      plan.srDescription,
                                      plan.srType,
                                      plan.contentType,
                                      this->m_selectedSRType != SRType::LocalStorage,
                                      plan.deviceConfig,
                                      plan.smConfig,
                                      const_cast<NewSRWizard*>(this));
        case ActionMode::Introduce:
            return new SrIntroduceAction(this->m_connection,
                                         plan.srUuid,
                                         plan.srName,
                                         plan.srDescription,
                                         plan.srType,
                                         plan.contentType,
                                         plan.deviceConfig,
                                         const_cast<NewSRWizard*>(this));
        case ActionMode::Reattach:
            if (!plan.srToReattach)
                return nullptr;
            return new SrReattachAction(plan.srToReattach,
                                        plan.srName,
                                        plan.srDescription,
                                        plan.deviceConfig,
                                        const_cast<NewSRWizard*>(this));
    }

    return nullptr;
}

QString NewSRWizard::getExistingSRRefByUuid(const QString& srUuid) const
{
    if (!this->m_connection || !this->m_connection->GetCache() || srUuid.isEmpty())
        return QString();

    const QList<QVariantMap> allSRs = this->m_connection->GetCache()->GetAllData("sr");
    for (const QVariantMap& srData : allSRs)
    {
        if (srData.value("uuid").toString() != srUuid)
            continue;

        QString srRef = srData.value("ref").toString();
        if (srRef.isEmpty())
            srRef = srData.value("opaque_ref").toString();
        return srRef;
    }

    return QString();
}

bool NewSRWizard::shouldUseIntroduce(const QString& srUuid) const
{
    if (srUuid.isEmpty())
        return false;

    if (!this->m_srToReattach)
        return true;

    return this->m_srToReattach->GetConnection() != this->m_connection;
}

QString NewSRWizard::getLocalSrTypeString() const
{
    const QString fs = this->m_localFilesystem.trimmed().toLower();
    if (fs == "xfs")
        return "xfs";
    if (fs == "lvm")
        return "lvm";

    // ext3/ext4 and generic ext map to "ext", same as C# local storage type.
    return "ext";
}

// C# NewSRWizard.CanShowLVMoHBASummaryPage: every LUN gets an SR with a name of its own
void NewSRWizard::nameFibreDevices()
{
    QStringList names;
    for (const QSharedPointer<SR>& sr : this->m_connection->GetCache()->GetAll<SR>(XenObjectType::SR))
        names.append(sr->GetName());

    for (int i = 0; i < this->m_plannedFibreDevices.size(); ++i)
    {
        QString name = this->m_srName;
        for (int n = 1; i > 0 && names.contains(name); ++n)
            name = QString("%1 (%2)").arg(this->m_srName).arg(n);
        this->m_plannedFibreDevices[i].srName = name;
        names.append(name);
    }
}

void NewSRWizard::updateSummary()
{
    QString summary;
    QTextStream stream(&summary);

    stream << QString("<b>Storage Repository Type:</b> %1<br>").arg(this->formatSRTypeString(this->m_selectedSRType));
    QStringList names;
    for (const FibreChannelDevice& device : this->m_plannedFibreDevices)
        names.append(device.srName);
    stream << QString("<b>Name:</b> %1<br>").arg((names.size() > 1 ? names.join(", ") : this->m_srName).toHtmlEscaped());
    if (!this->m_srDescription.isEmpty())
        stream << QString("<b>Description:</b> %1<br>").arg(this->m_srDescription.toHtmlEscaped());

    stream << "<br>";

    switch (this->m_selectedSRType)
    {
        case SRType::NFS:
        case SRType::NFS_ISO:
        case SRType::CIFS:
        case SRType::CIFS_ISO:
            stream << QString("<b>Server:</b> %1<br>").arg(this->m_server.toHtmlEscaped());
            stream << QString("<b>Server Path:</b> %1<br>").arg(this->m_serverPath.toHtmlEscaped());
            stream << QString("<b>Port:</b> %1<br>").arg(this->m_port);
            if (this->m_selectedSRType == SRType::NFS || this->m_selectedSRType == SRType::NFS_ISO)
                stream << QString("<b>NFS Version:</b> %1<br>").arg(this->m_nfsVersion);
            if (this->m_selectedSRType == SRType::CIFS || this->m_selectedSRType == SRType::CIFS_ISO)
            {
                stream << QString("<b>Username:</b> %1<br>").arg(this->m_username.toHtmlEscaped());
                if (!this->m_password.isEmpty())
                    stream << QString("<b>Password:</b> %1<br>").arg(QString("*").repeated(this->m_password.length()));
            }
            break;
        case SRType::LocalStorage:
            if (!this->m_forceReattach)
                stream << QString("<b>Server:</b> %1<br>").arg(this->ui->localHostComboBox->currentText().toHtmlEscaped());
            stream << QString("<b>Device/Path:</b> %1<br>").arg(this->m_localPath.toHtmlEscaped());
            stream << QString("<b>Filesystem:</b> %1<br>").arg(this->m_localFilesystem);
            break;
        case SRType::iSCSI:
            if (this->m_provisioningGroup && this->m_provisioningGroup->isVisibleTo(this->ui->pageConfiguration))
                stream << QString("<b>Provisioning:</b> %1<br>")
                              .arg(this->m_gfs2ProvisioningRadio && this->m_gfs2ProvisioningRadio->isChecked()
                                       ? tr("Clustered (gfs2)")
                                       : tr("Standard"));
            stream << QString("<b>Target:</b> %1:%2<br>").arg(this->m_iscsiTarget.toHtmlEscaped()).arg(this->m_iscsiPort);
            stream << QString("<b>Target IQN:</b> %1<br>").arg(this->m_iscsiTargetIQN.toHtmlEscaped());
            stream << QString("<b>LUN:</b> %1<br>").arg(this->m_iscsiLUN.toHtmlEscaped());
            if (this->m_iscsiUseChap)
                stream << QString("<b>CHAP User:</b> %1<br>").arg(this->m_iscsiChapUsername.toHtmlEscaped());
            break;
        case SRType::HBA:
        case SRType::FCoE:
            if (this->m_provisioningGroup && this->m_provisioningGroup->isVisibleTo(this->ui->pageConfiguration))
            {
                // An SR that is reattached keeps its type
                QStringList provisioning;
                for (const FibreChannelDevice& device : this->m_plannedFibreDevices)
                    provisioning.append(device.srType == "gfs2" ? tr("Clustered (gfs2)") : tr("Standard"));
                provisioning.removeDuplicates();
                stream << QString("<b>Provisioning:</b> %1<br>").arg(provisioning.join(", "));
            }
            stream << tr("<b>Configuration:</b> Selected Fibre Channel devices will be used.<br>");
            break;
    }

    this->ui->summaryTextEdit->setHtml(summary);
}

// C# NewSRWizard.AskUserIfShouldContinue. Two pools that write to the same SR destroy its data
bool NewSRWizard::confirmAttach(const QList<PlannedAction>& plans)
{
    if (this->m_srToReattach && this->m_srToReattach->HasPBDs())
    {
        QMessageBox::critical(this, this->windowTitle(),
                              tr("The SR '%1' is in use on '%2' and cannot be introduced. You must detach the SR from '%2' before using it again.")
                                  .arg(this->m_srToReattach->GetName(), this->m_connection->GetName()));
        return false;
    }

    // ISO libraries are only read. For a block device that was just found to have an SR, the user has already chosen
    const bool alreadyAsked = !this->m_srToReattach &&
                              (this->m_selectedSRType == SRType::iSCSI || this->m_selectedSRType == SRType::HBA || this->m_selectedSRType == SRType::FCoE);
    const PlannedAction& plan = plans.first();
    if (plan.mode == ActionMode::Create || plan.contentType == "iso" || alreadyAsked)
        return true;

    XenConnection* usedBy = nullptr;
    QString usedByName;
    this->isSrUuidInAnyConnectedPool(plan.srUuid, &usedBy, &usedByName);

    QString question;
    if (usedBy && usedBy != this->m_connection)
    {
        question = tr("The SR '%1' also belongs to '%2'. Make sure that it is detached there, and that no server not connected to %3 uses it. "
                      "Failure to do so may result in data loss.\n\nDo you want to attach it to '%4'?")
                       .arg(usedByName, usedBy->GetName(), XENADMIN_BRANDING_NAME, this->m_connection->GetName());
    } else
    {
        question = tr("Warning: you must ensure that the following SR is not in use by any server not connected to %1. "
                      "Failure to do so may result in data loss.\n\nSR: %2\n\nDo you want to reattach the SR?")
                       .arg(XENADMIN_BRANDING_NAME, this->m_srToReattach ? this->m_srToReattach->GetName() : plan.srUuid);
    }
    return QMessageBox::warning(this, this->windowTitle(), question, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
}

void NewSRWizard::accept()
{
    this->collectNameAndDescription();
    this->collectConfiguration();

    if (!this->m_connection || !this->m_connection->IsConnected())
    {
        QMessageBox::critical(this, tr("Error"), tr("Not connected to XenServer. Please reconnect and try again."));
        return;
    }

    QSharedPointer<Pool> pool = this->m_connection->GetCache()->GetPoolOfOne();
    if (pool.isNull())
    {
        QMessageBox::critical(this, tr("Error"), tr("Failed to get pool information. Connection may be lost."));
        return;
    }

    const bool newLocalStorage = this->m_selectedSRType == SRType::LocalStorage && !this->m_forceReattach;
    const QSharedPointer<Host> host = newLocalStorage ? this->selectedLocalHost() : pool->GetMasterHost();

    QString planningError;
    const QList<PlannedAction> plans = this->buildPlannedActions(host, planningError);
    if (!planningError.isEmpty() || plans.isEmpty())
    {
        QMessageBox::critical(this, tr("Error"), planningError.isEmpty() ? tr("No storage operation can be started with current selection.") : planningError);
        return;
    }

    if (!this->confirmAttach(plans))
        return;

    QList<AsyncOperation*> actions;
    actions.reserve(plans.size());
    for (const PlannedAction& plan : plans)
    {
        AsyncOperation* action = this->createActionFromPlan(plan);
        if (!action)
        {
            qDeleteAll(actions);
            QMessageBox::critical(this, tr("Error"), tr("Failed to prepare storage operation."));
            return;
        }
        actions.append(action);
    }

    AsyncOperation* rootAction = nullptr;
    if (actions.size() == 1)
    {
        rootAction = actions.first();
    } else
    {
        rootAction = new ParallelAction(tr("Creating Storage Repositories"),
                                        tr("Creating storage repositories..."),
                                        tr("Storage repository operations completed"),
                                        actions,
                                        this->m_connection,
                                        false,
                                        true,
                                        ParallelAction::DEFAULT_MAX_PARALLEL_OPERATIONS,
                                        this);
    }

    ActionProgressDialog progressDialog(rootAction, this);
    if (plans.size() == 1)
    {
        switch (plans.first().mode)
        {
            case ActionMode::Create:
                progressDialog.setWindowTitle(tr("Creating Storage Repository"));
                break;
            case ActionMode::Introduce:
                progressDialog.setWindowTitle(tr("Introducing Storage Repository"));
                break;
            case ActionMode::Reattach:
                progressDialog.setWindowTitle(tr("Reattaching Storage Repository"));
                break;
        }
    } else
    {
        progressDialog.setWindowTitle(tr("Creating Storage Repositories"));
    }

    progressDialog.exec(); // Shows the error if there is one

    if (rootAction->IsCompleted() && !rootAction->HasError())
    {
        const QString successMsg = plans.size() == 1
                                       ? (plans.first().mode == ActionMode::Create
                                              ? tr("Storage Repository '%1' has been created successfully.")
                                              : (plans.first().mode == ActionMode::Introduce
                                                     ? tr("Storage Repository '%1' has been introduced successfully.")
                                                     : tr("Storage Repository '%1' has been reattached successfully.")))
                                             .arg(this->m_srName)
                                       : tr("%1 storage repository operations finished successfully.").arg(plans.size());
        QMessageBox::information(this, tr("Success"), successMsg);
        QDialog::accept();
        return;
    }

    // Only the LUNs that failed are left for the next try
    if (this->m_selectedSRType != SRType::HBA && this->m_selectedSRType != SRType::FCoE)
        return;
    const QList<FibreChannelDevice> devices = this->m_hasPlannedFibreDevices ? this->m_plannedFibreDevices : this->getSelectedFibreDevices();
    QList<FibreChannelDevice> remaining;
    for (int i = 0; i < devices.size(); ++i)
    {
        if (!actions.at(i)->IsCompleted() || actions.at(i)->HasError())
            remaining.append(devices.at(i));
    }
    if (remaining.size() == devices.size())
        return;
    this->m_plannedFibreDevices = remaining;
    this->m_hasPlannedFibreDevices = true;
    QMessageBox::warning(this, this->windowTitle(),
                         tr("%1 of %2 storage repositories were created or attached. Finish now tries only the others again.")
                             .arg(devices.size() - remaining.size()).arg(devices.size()));
}

QString NewSRWizard::getSRTypeString() const
{
    switch (this->m_selectedSRType)
    {
        case SRType::NFS:
            return "nfs";
        case SRType::iSCSI:
            return this->getSelectedBlockSrType();
        case SRType::LocalStorage:
            return this->getLocalSrTypeString();
        case SRType::CIFS:
            return "smb";
        case SRType::HBA:
            return this->getSelectedBlockSrType();
        case SRType::FCoE:
            return "lvmofcoe";
        case SRType::NFS_ISO:
        case SRType::CIFS_ISO:
            return "iso";
    }
    return "nfs";
}

QString NewSRWizard::getContentType() const
{
    switch (this->m_selectedSRType)
    {
        case SRType::NFS_ISO:
        case SRType::CIFS_ISO:
            return "iso";
        default:
            return QString();
    }
}

QVariantMap NewSRWizard::getDeviceConfig() const
{
    QVariantMap config;
    switch (this->m_selectedSRType)
    {
        case SRType::NFS:
        case SRType::NFS_ISO:
            config["server"] = this->m_server;
            config["serverpath"] = this->m_serverPath;
            if (this->m_nfsVersion != "3")
                config["nfsversion"] = this->m_nfsVersion;
            break;
        case SRType::CIFS:
        case SRType::CIFS_ISO:
        {
            if (this->m_selectedSRType == SRType::CIFS_ISO)
            {
                QString sharePath = this->m_serverPath;
                if (!sharePath.startsWith("//"))
                {
                    const QString normalizedPath = sharePath.startsWith("/") ? sharePath.mid(1) : sharePath;
                    sharePath = QString("//%1/%2").arg(this->m_server, normalizedPath);
                }
                config["location"] = sharePath;
                config["type"] = "cifs";

                // ISO shares can optionally point to a sub-path via iso_path.
                const QStringList bits = sharePath.split("/", Qt::SkipEmptyParts);
                if (bits.size() > 2)
                {
                    config["location"] = QString("//%1/%2").arg(bits[0], bits[1]);
                    config["iso_path"] = QString("/") + bits.mid(2).join("/");
                }

                if (!this->m_username.isEmpty())
                    config["username"] = this->m_username;
                if (!this->m_password.isEmpty())
                    config["cifspassword"] = this->m_password;
            } else
            {
                config["server"] = smbShare(this->m_server, this->m_serverPath);
                if (!this->m_username.isEmpty())
                    config["username"] = this->m_username;
                if (!this->m_password.isEmpty())
                    config["password"] = this->m_password;
            }
            break;
        }
        case SRType::iSCSI:
            // What the probe found, if anything, and over it what the user selected (C# LVMoISCSI.GetDeviceConfig)
            if (!this->m_selectedSRUuid.isEmpty())
                config = this->m_iscsiProbeSelectedConfig;
            config["target"] = this->m_iscsiTarget;
            config["targetIQN"] = this->m_iscsiTargetIQN;
            config["port"] = QString::number(this->m_iscsiPort);
            config["SCSIid"] = this->m_iscsiScsiId;
            if (this->m_iscsiUseChap)
            {
                config["chapuser"] = this->m_iscsiChapUsername;
                config["chappassword"] = this->m_iscsiChapPassword;
            }
            break;
        case SRType::LocalStorage:
            config["device"] = this->m_localPath;
            break;
        case SRType::HBA:
        case SRType::FCoE:
            // Per-device configs are built in buildPlannedActions().
            break;
    }

    if (this->m_selectedSRType == SRType::NFS_ISO)
    {
        QString location = this->m_serverPath;
        if (!location.startsWith(":") && !location.startsWith("/"))
            location.prepend('/');
        config["location"] = QString("%1:%2").arg(this->m_server, location);
        config["type"] = "nfs_iso";
        if (this->m_nfsVersion != "3")
            config["nfsversion"] = this->m_nfsVersion;
    }

    return config;
}

QString NewSRWizard::getSelectedNfsVersion() const
{
    if (!this->ui || !this->ui->nfsVersionComboBox)
        return "3";

    const QString version = this->ui->nfsVersionComboBox->currentData().toString().trimmed();
    return version.isEmpty() ? "3" : version;
}

QVariantMap NewSRWizard::getSMConfig() const
{
    QVariantMap smConfig;
    if (this->m_selectedSRType == SRType::NFS_ISO)
        smConfig["iso_type"] = "nfs_iso";
    else if (this->m_selectedSRType == SRType::CIFS_ISO)
        smConfig["iso_type"] = "cifs";

    return smConfig;
}

QString NewSRWizard::formatSRTypeString(SRType srType) const
{
    switch (srType)
    {
        case SRType::NFS:
            return tr("NFS Virtual Disk Storage");
        case SRType::iSCSI:
            return tr("Software iSCSI");
        case SRType::LocalStorage:
            return tr("Local Storage");
        case SRType::CIFS:
            return tr("CIFS Storage");
        case SRType::HBA:
            return tr("Hardware HBA (Fibre Channel)");
        case SRType::FCoE:
            return tr("Fibre Channel over Ethernet (FCoE)");
        case SRType::NFS_ISO:
            return tr("NFS ISO Library");
        case SRType::CIFS_ISO:
            return tr("CIFS ISO Library");
    }
    return tr("Unknown");
}
