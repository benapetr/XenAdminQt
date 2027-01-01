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

#include "drfailoverwizard.h"
#include "ui_drfailoverwizard.h"
#include "actionprogressdialog.h"
#include "closewithconnection.h"
#include "iscsideviceconfigdialog.h"
#include "newsrwizard.h"
#include "../commands/vm/vmoperationhelpers.h"
#include "../iconmanager.h"
#include "../mainwindow.h"
#include "../widgets/wizardnavigationpane.h"
#include "xenlib/operations/multipleaction.h"
#include "xenlib/xen/pool.h"
#include "xenlib/xen/role.h"
#include "xenlib/xen/sr.h"
#include "xenlib/xen/vdi.h"
#include "xenlib/xen/vm.h"
#include "xenlib/xen/vmappliance.h"
#include "xenlib/xen/actions/pool/disablehaaction.h"
#include "xenlib/xen/actions/pool/enablehaaction.h"
#include "xenlib/xen/actions/sr/srrepairaction.h"
#include "xenlib/xen/actions/vm/shutdownapplianceaction.h"
#include "xenlib/xen/actions/vm/vmshutdownaction.h"
#include "xenlib/xencache.h"
#include "xenlib/xensearch/common.h"
#include <QDateTime>
#include <QHash>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QTimer>

namespace
{
    QHash<XenConnection*, QPointer<DrFailoverWizard>> openWizards;

    QSharedPointer<SR> findSr(XenConnection* connection, const QString& uuid)
    {
        for (const QSharedPointer<SR>& sr : connection->GetCache()->GetAll<SR>(XenObjectType::SR))
        {
            if (sr && sr->GetUUID() == uuid)
                return sr;
        }
        return QSharedPointer<SR>();
    }

    QString typeName(const QString& srType)
    {
        return XenSearch::PropertyAccessors::EnumDisplayName(XenSearch::PropertyNames::sr_type, srType);
    }

    AsyncOperation* shutDownVm(const QSharedPointer<VM>& vm, bool hard)
    {
        if (!hard && vm->GetAllowedOperations().contains("clean_shutdown"))
            return new VMCleanShutdown(vm);
        return new VMHardShutdown(vm);
    }

    //! What the user can click to solve a problem
    QString solutionText(const DrCheckResult& result)
    {
        const bool several = result.vmRefs.size() > 1;
        switch (result.problem)
        {
            case DrCheckResult::HaEnabled:
                return DrFailoverWizard::tr("Turn HA off");
            case DrCheckResult::Running:
                return !result.applianceRef.isEmpty() ? DrFailoverWizard::tr("Shut down vApp") : several ? DrFailoverWizard::tr("Shut down VMs") : DrFailoverWizard::tr("Shut down VM");
            case DrCheckResult::NewerExists:
                return several ? DrFailoverWizard::tr("Delete VMs...") : DrFailoverWizard::tr("Delete VM...");
            case DrCheckResult::StorageMissing:
            case DrCheckResult::StorageDetached:
                return result.missingSrs.size() > 1 ? DrFailoverWizard::tr("Attach SRs") : DrFailoverWizard::tr("Attach SR");
            default:
                return QString();
        }
    }
}

DrFailoverWizard::DrFailoverWizard(QSharedPointer<Pool> pool, QWidget* parent)
    : QWizard(parent), ui(new Ui::DrFailoverWizard), m_pool(pool), m_connection(pool->GetConnection())
{
    this->ui->setupUi(this);
    this->setWizardStyle(QWizard::ModernStyle);
    this->setOption(QWizard::NoCancelButtonOnLastPage);
    this->setAttribute(Qt::WA_DeleteOnClose);

    if (Role::ConnectionRequiresRbac(this->m_connection))
    {
        this->ui->pageRbac->SetPermissionChecks({this->m_connection},
                                                {{tr("A %1 user does not have sufficient permissions to use Disaster Recovery. Log in as a different user with sufficient privileges and try again."),
                                                  {"DR_task.async_create"}}});
    } else
    {
        this->removePage(Page_Rbac);
    }
    this->setStartId(this->page(Page_Rbac) ? Page_Rbac : Page_Welcome);

    // There is no way back once the recovery has begun, and none once the cleanup is done
    this->ui->pagePrecheck->setCommitPage(true);
    this->ui->pageRecover->setCommitPage(true);
    this->ui->pageRecover->setButtonText(QWizard::CommitButton, this->buttonText(QWizard::NextButton));
    this->ui->pageFirst->SetComplete(true);
    this->ui->pageReport->SetComplete(true);

    this->m_navigationPane = new WizardNavigationPane(this);
    QVector<WizardNavigationPane::Step> steps;
    for (const QString& title : {tr("Welcome"), tr("Before You Start"), tr("Locate Mirrored SRs"), tr("Select vApps & VMs"), tr("Pre-checks"), tr("Progress"), tr("Summary")})
        steps.append({title, QIcon()});
    if (this->page(Page_Rbac))
        steps.prepend({tr("Permission Checks"), QIcon()});
    this->m_navigationPane->setSteps(steps);
    this->setSideWidget(this->m_navigationPane);
    connect(this, &QWizard::currentIdChanged, this, [this](int id)
    {
        if (id >= 0)
            this->m_navigationPane->setCurrentStep(this->page(Page_Rbac) ? id : id - Page_Welcome);
    });

    // Welcome
    this->ui->labelFailover->setText(tr("Fail over critical vApps and virtual machines to pool '%1' on your disaster recovery (DR) site.").arg(pool->GetName()));
    this->ui->labelDryRun->setText(tr("In a test failover, vApps and VMs are recovered to pool '%1' on the DR site but will not be started up, enabling you to validate your failover and recovery procedures while maintaining regular business operations at your primary data site.").arg(pool->GetName()));
    const auto choose = [this](DrWizardType type)
    {
        this->m_type = type;
        this->updateTexts();
        this->ui->pageWelcome->SetComplete(true);
    };
    connect(this->ui->radioFailover, &QRadioButton::clicked, this, [choose]() { choose(DrWizardType::Failover); });
    connect(this->ui->radioFailback, &QRadioButton::clicked, this, [choose]() { choose(DrWizardType::Failback); });
    connect(this->ui->radioDryRun, &QRadioButton::clicked, this, [choose]() { choose(DrWizardType::DryRun); });

    // Locate Mirrored SRs
    this->ui->srTable->setColumnCount(4);
    this->ui->srTable->setHorizontalHeaderLabels({tr("Name"), tr("Description"), tr("Type"), tr("VM configuration data")});
    this->ui->srTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    this->ui->srTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    this->ui->srTable->verticalHeader()->setVisible(false);
    auto* findMenu = new QMenu(this);
    findMenu->addAction(tr("Find Software &iSCSI SRs..."), this, [this]() { this->findSrs(true); });
    findMenu->addAction(tr("Find Hardware &HBA SRs..."), this, [this]() { this->findSrs(false); });
    this->ui->findSrsButton->setMenu(findMenu);
    connect(this->ui->srTable, &QTableWidget::itemChanged, this, &DrFailoverWizard::updateStoragePage);
    const auto tickAllSrs = [this](Qt::CheckState state)
    {
        for (int row = 0; row < this->ui->srTable->rowCount(); ++row)
            this->ui->srTable->item(row, 0)->setCheckState(state);
    };
    connect(this->ui->selectAllSrsButton, &QPushButton::clicked, this, [tickAllSrs]() { tickAllSrs(Qt::Checked); });
    connect(this->ui->clearAllSrsButton, &QPushButton::clicked, this, [tickAllSrs]() { tickAllSrs(Qt::Unchecked); });

    // Select vApps & VMs
    connect(this->ui->applianceTree, &QTreeWidget::itemChanged, this, &DrFailoverWizard::updateAppliancesPage);
    const auto tickAllVms = [this](Qt::CheckState state)
    {
        for (int i = 0; i < this->ui->applianceTree->topLevelItemCount(); ++i)
        {
            QTreeWidgetItem* pool = this->ui->applianceTree->topLevelItem(i);
            for (int j = 0; j < pool->childCount(); ++j)
            {
                if (!pool->isDisabled())
                    pool->child(j)->setCheckState(0, state);
            }
        }
    };
    connect(this->ui->selectAllVmsButton, &QPushButton::clicked, this, [tickAllVms]() { tickAllVms(Qt::Checked); });
    connect(this->ui->clearAllVmsButton, &QPushButton::clicked, this, [tickAllVms]() { tickAllVms(Qt::Unchecked); });
    this->ui->radioStart->setChecked(true);

    // Pre-checks
    this->ui->precheckTree->header()->setStretchLastSection(false);
    this->ui->precheckTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    this->ui->precheckTree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    connect(this->ui->hideSuccessfulCheckBox, &QCheckBox::toggled, this, &DrFailoverWizard::showPrechecks);
    connect(this->ui->checkAgainButton, &QPushButton::clicked, this, &DrFailoverWizard::runPrechecks);
    connect(this->ui->resolveAllButton, &QPushButton::clicked, this, [this]()
    {
        QList<DrCheckResult> problems;
        for (const DrCheckResult& check : this->m_checks)
        {
            if (check.IsProblem())
                problems.append(check);
        }
        this->solve(problems);
    });

    // Progress
    this->ui->recoverTable->setColumnCount(3);
    this->ui->recoverTable->setHorizontalHeaderLabels({tr("Task"), tr("Recover from"), tr("Status")});
    this->ui->recoverTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    this->ui->recoverTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    this->ui->recoverTable->verticalHeader()->setVisible(false);
    connect(this->ui->openLogButton, &QPushButton::clicked, this, [this]() { MainWindow::ViewLogFiles(this); });

    if (this->m_connection)
        connect(this->m_connection, &XenConnection::BeforeConnectionEnd, this, [this]() { this->m_connectionLost = true; });
    CloseWithConnection::Register(this, this->m_connection);
}

DrFailoverWizard::~DrFailoverWizard()
{
    if (this->m_srCheck)
        this->m_srCheck->Cancel();
    if (this->m_precheck)
        this->m_precheck->Cancel();
    delete this->ui;
}

void DrFailoverWizard::ShowFor(QSharedPointer<Pool> pool, QWidget* parent)
{
    if (!pool || !pool->GetConnection())
        return;

    QPointer<DrFailoverWizard>& wizard = openWizards[pool->GetConnection()];
    if (wizard)
    {
        wizard->raise();
        wizard->activateWindow();
        return;
    }
    wizard = new DrFailoverWizard(pool, parent);
    wizard->show();
}

bool DrFailoverWizard::run(AsyncOperation* action, bool canCancel)
{
    ActionProgressDialog dialog(action, this);
    dialog.setShowCancel(canCancel);
    dialog.exec();
    return action->IsCompleted() && !this->m_connectionLost;
}

void DrFailoverWizard::updateTexts()
{
    const QString pool = this->m_pool->GetName();
    const bool failback = this->m_type == DrWizardType::Failback;
    const bool dryRun = this->m_type == DrWizardType::DryRun;
    const auto text = [&](const QString& failover, const QString& failbackText, const QString& dryRunText) { return failback ? failbackText : dryRun ? dryRunText : failover; };

    this->setWindowTitle(text(tr("Disaster Recovery - Failover to pool '%1'"), tr("Disaster Recovery - Failback to pool '%1'"), tr("Disaster Recovery - Test Failover to pool '%1'")).arg(pool));

    this->ui->pageFirst->setTitle(text(tr("Failover prerequisites"), tr("Failback prerequisites"), tr("Test failover prerequisites")));
    this->ui->labelFirst1->setText(text(
        tr("This wizard will take you through the steps needed to fail over your critical vApps and VMs in the event of a site/datacenter failure at your primary data site."),
        tr("This wizard will take you through the steps needed to fail back vApps and VMs to your primary data site."),
        tr("This wizard will take you through the steps needed to perform a test failover of your critical vApps and VMs. The vApps and VMs you select will be recovered to pool '%1' on the DR site but will not be started up.").arg(pool)));
    this->ui->labelFirst2->setText(text(
        tr("Configuration information for the vApps and VMs to be recovered will be retrieved from remote storage mirrors. Before failover begins, the wizard will run a number of checks to ensure that the selected vApps and VMs can be brought back up on your DR site."),
        tr("Configuration information for the vApps and VMs to be failed back will be retrieved from remote storage mirrors. Before failback begins, the wizard will run a number of checks to ensure that the selected vApps and VMs can be recovered to your primary data site."),
        tr("Configuration information for the vApps and VMs to be failed over will be retrieved from remote storage mirrors. Before test failover begins, the wizard will run a number of checks to ensure that the selected vApps and VMs can be recovered to your DR site.")));
    this->ui->labelFirst3->setText(tr("You will need to provide information about the following as you step through this wizard:\n\n"
                                      "• The storage mirrors where the vApp and VM configuration data is currently stored.\n• %1")
        .arg(failback ? tr("Which vApps and VMs you want to fail back.") : tr("Which vApps and VMs you want to fail over to the DR site.")));
    this->ui->labelFirst4->setText(QString("<b>%1</b><br>%2").arg(tr("IMPORTANT"),
        failback ? tr("Before failback can take place, storage mirroring - remote replication of your VM data - must be halted.")
                 : tr("Before failover can take place, storage mirroring - remote replication of your VM data - must be halted.")));
    this->ui->labelFirst4->setVisible(!dryRun);

    this->ui->labelStorage->setText(failback
        ? tr("Select the storage repositories (SRs) containing the configuration data for the VMs and vApps that you want to fail back. If you know which SRs contain your VMs' disks, you can also include them now.")
        : tr("Select the storage repositories (SRs) containing the VM configuration data for the VMs and vApps that you want to fail over. If you know which SRs contain your VMs' disks, you can also include them now."));

    this->ui->pageAppliances->setTitle(failback ? tr("Select the vApps or individual virtual machines to fail back to the target pool")
                                                : tr("Select the vApps or individual virtual machines to fail over to the target pool"));
    this->ui->labelAppliances->setText(failback
        ? tr("Select the vApps and individual VMs you want to fail back and specify the required power state for them after they have been recovered to pool '%1'.").arg(pool)
        : tr("Select the vApps and individual VMs you want to recover and specify the required power state for them after they have been recovered."));
    this->ui->radioStart->setText(failback ? tr("S&tart up all failed back vApps and VMs immediately") : tr("S&tart up all recovered vApps and VMs immediately"));
    this->ui->radioPaused->setText(tr("Sta&rt up recovered vApps and VMs in a paused state"));
    this->ui->radioDoNotStart->setText(failback ? tr("&Do not start up failed back vApps and VMs") : tr("&Do not start up recovered vApps and VMs"));
    // The VMs of a test must not run, because the original ones do
    this->ui->radioStart->setVisible(!dryRun);
    this->ui->radioPaused->setVisible(dryRun);
    if (!this->ui->radioDoNotStart->isChecked())
        (dryRun ? this->ui->radioPaused : this->ui->radioStart)->setChecked(true);

    this->ui->pagePrecheck->setTitle(failback ? tr("Check that the selected vApps and VMs can be failed back") : tr("Check that the selected vApps and VMs can be failed over"));
    this->ui->labelPrecheck->setText(failback
        ? tr("Pre-checks are performed to ensure that the selected vApps and VMs can be failed back to the selected pool. Please take appropriate action to resolve any issues.")
        : tr("Pre-checks are performed to ensure that the selected vApps and VMs can be failed over. Please take appropriate action to resolve any issues."));
    this->ui->pagePrecheck->setButtonText(QWizard::CommitButton, failback ? tr("F&ail Back") : tr("F&ail Over"));

    this->ui->pageRecover->setTitle(text(tr("Progress of failover to pool '%1'"), tr("Progress of failback to pool '%1'"), tr("Progress of test failover to pool '%1'")).arg(pool));
    this->ui->labelRecover->setText(text(tr("Failover is in progress. This may take some time."), tr("Failback is in progress. This may take some time."), tr("Test failover is in progress. This may take some time.")));
    this->ui->pageReport->setTitle(text(tr("Summary of failover to pool '%1'"), tr("Summary of failback to pool '%1'"), tr("Summary of test failover to pool '%1'")).arg(pool));
}

void DrFailoverWizard::initializePage(int id)
{
    QWizard::initializePage(id);
    switch (id)
    {
        case Page_Storage:
            this->checkPoolSrs();
            break;
        case Page_Appliances:
            this->populateAppliances();
            break;
        case Page_Precheck:
            this->runPrechecks();
            break;
        case Page_Recover:
            this->startRecovery();
            break;
        case Page_Report:
            this->ui->reportEdit->setPlainText(this->m_report.join('\n'));
            break;
        default:
            break;
    }
}

void DrFailoverWizard::cleanupPage(int id)
{
    // The user goes back
    if (id == Page_Storage && this->m_srCheck)
        this->m_srCheck->Cancel();
    if (id == Page_Precheck && this->m_precheck)
        this->m_precheck->Cancel();
    QWizard::cleanupPage(id);
}

bool DrFailoverWizard::validateCurrentPage()
{
    if (this->m_connectionLost)
        return false;

    switch (this->currentId())
    {
        case Page_Storage:
            if (!this->loadMetadata())
                return false;
            break;
        case Page_Appliances:
            this->m_selection = this->selection();
            break;
        case Page_Recover:
            this->cleanUp();
            if (this->m_connectionLost)
                return false;
            break;
        default:
            break;
    }
    return QWizard::validateCurrentPage();
}

// ---------------------------------------------------------------------------------------------------------------------
// Locate Mirrored SRs

void DrFailoverWizard::checkPoolSrs()
{
    const QStringList ticked = this->tickedSrs();
    this->ui->srTable->setRowCount(0);

    auto* check = new DrGetSupportedSrsAction(this->m_connection);
    this->m_srCheck = check;
    connect(check, &AsyncOperation::ended, this, [this, check, ticked]()
    {
        if (this->m_srCheck != check)
            return;
        this->m_srCheck.clear();
        XenCache* cache = this->m_connection->GetCache();
        for (const QString& ref : check->GetSrRefs())
        {
            const QSharedPointer<SR> sr = cache->ResolveObject<SR>(ref);
            if (!sr)
                continue;
            bool hasMetadata = false;
            for (const QSharedPointer<VDI>& vdi : cache->GetAll<VDI>(XenObjectType::VDI))
                hasMetadata = hasMetadata || (vdi && vdi->SRRef() == ref && vdi->GetType() == "metadata");
            this->addSrRow({sr->GetUUID(), sr->GetName(), sr->GetDescription(), hasMetadata}, sr->GetType(), ticked.contains(sr->GetUUID()));
        }
        for (const DrDevice& device : this->m_devices)
        {
            for (const DrSrInfo& sr : device.srs)
                this->addSrRow(sr, device.srType, ticked.contains(sr.uuid));
        }
        this->updateStoragePage();
    }, Qt::QueuedConnection);
    connect(check, &AsyncOperation::ended, check, &QObject::deleteLater, Qt::QueuedConnection);
    check->RunAsync();
    this->updateStoragePage();
}

void DrFailoverWizard::addSrRow(const DrSrInfo& sr, const QString& type, bool checked)
{
    for (int row = 0; row < this->ui->srTable->rowCount(); ++row)
    {
        if (this->ui->srTable->item(row, 0)->data(Qt::UserRole).toString() == sr.uuid)
            return;
    }

    const int row = this->ui->srTable->rowCount();
    auto* name = new QTableWidgetItem(sr.name);
    name->setData(Qt::UserRole, sr.uuid);
    name->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
    name->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
    this->ui->srTable->insertRow(row);
    this->ui->srTable->setItem(row, 0, name);
    this->ui->srTable->setItem(row, 1, new QTableWidgetItem(sr.description));
    this->ui->srTable->setItem(row, 2, new QTableWidgetItem(typeName(type)));
    this->ui->srTable->setItem(row, 3, new QTableWidgetItem(sr.hasMetadata ? tr("Yes") : tr("No")));
}

QStringList DrFailoverWizard::tickedSrs() const
{
    QStringList uuids;
    for (int row = 0; row < this->ui->srTable->rowCount(); ++row)
    {
        const QTableWidgetItem* item = this->ui->srTable->item(row, 0);
        if (item && item->checkState() == Qt::Checked)
            uuids.append(item->data(Qt::UserRole).toString());
    }
    return uuids;
}

void DrFailoverWizard::updateStoragePage()
{
    const bool checking = !this->m_srCheck.isNull();
    const int ticked = this->tickedSrs().size();
    this->ui->storageProgress->setVisible(checking);
    this->ui->findSrsButton->setEnabled(!checking);
    this->ui->selectAllSrsButton->setEnabled(ticked < this->ui->srTable->rowCount());
    this->ui->clearAllSrsButton->setEnabled(ticked > 0);
    this->ui->pageStorage->SetComplete(!checking && ticked > 0);
}

void DrFailoverWizard::findSrs(bool iscsi)
{
    QVariantMap deviceConfig;
    if (iscsi)
    {
        IscsiDeviceConfigDialog dialog(this->m_connection, this);
        if (dialog.exec() != QDialog::Accepted || this->m_connectionLost)
            return;
        deviceConfig = dialog.GetDeviceConfig();
    }

    const QString type = iscsi ? "lvmoiscsi" : "lvmohba";
    auto* action = new DrFindSrsAction(this->m_connection, type, deviceConfig);
    const bool succeeded = this->run(action, true);
    const QList<DrDevice> devices = action->GetDevices();
    action->deleteLater();
    if (!succeeded)
        return;

    if (devices.isEmpty())
    {
        QMessageBox::information(this, this->windowTitle(), tr("No Storage Repositories were found."));
        return;
    }
    const int before = this->ui->srTable->rowCount();
    this->m_devices += devices;
    for (const DrDevice& device : devices)
    {
        for (const DrSrInfo& sr : device.srs)
            this->addSrRow(sr, device.srType, sr.hasMetadata);
    }
    if (this->ui->srTable->rowCount() == before)
        QMessageBox::information(this, this->windowTitle(), tr("The Storage Repositories that were found are in the list already."));
}

bool DrFailoverWizard::attachDevice(const DrDevice& device)
{
    auto* action = new DrTaskCreateAction(this->m_connection, device);
    const bool succeeded = this->run(action, true);
    // Even if it didn't succeed, the server can have a task by now
    if (!action->GetTaskRef().isEmpty())
    {
        QStringList names;
        for (const DrSrInfo& sr : device.srs)
            names.append(sr.name);
        this->m_tasks.append({action->GetTaskRef(), names.join(", ")});
        this->m_introducedSrs += action->GetIntroducedSrRefs();
    }
    action->deleteLater();
    return succeeded;
}

bool DrFailoverWizard::attachKnownSr(const QSharedPointer<SR>& sr)
{
    if (sr->GetPBDRefs().isEmpty())
        return NewSRWizard(this->m_connection, sr, MainWindow::instance()).exec() == QDialog::Accepted && !this->m_connectionLost;

    auto* action = new SrRepairAction(sr);
    const bool succeeded = this->run(action, true);
    action->deleteLater();
    return succeeded;
}

bool DrFailoverWizard::loadMetadata()
{
    const QStringList ticked = this->tickedSrs();
    QStringList done;
    for (const QString& uuid : ticked)
    {
        const QSharedPointer<SR> sr = findSr(this->m_connection, uuid);
        if (!sr)
            continue;
        done.append(uuid);
        if (sr->IsBroken() && !this->attachKnownSr(sr))
            return false;
    }
    for (DrDevice device : this->m_devices)
    {
        QList<DrSrInfo> wanted;
        for (const DrSrInfo& sr : device.srs)
        {
            if (ticked.contains(sr.uuid) && !done.contains(sr.uuid))
            {
                wanted.append(sr);
                done.append(sr.uuid);
            }
        }
        device.srs = wanted;
        if (!wanted.isEmpty() && !this->attachDevice(device))
            return false;
    }

    auto* action = new DrLoadMetadataAction(this->m_connection, ticked);
    const bool succeeded = this->run(action, true);
    this->m_pools = action->GetPools();
    const QStringList errors = action->GetErrors();
    action->deleteLater();
    if (!succeeded)
        return false;

    if (!errors.isEmpty())
        QMessageBox::warning(this, this->windowTitle(), tr("VM configuration data on these Storage Repositories could not be read:\n\n%1").arg(errors.join('\n')));
    else if (this->m_pools.isEmpty())
        QMessageBox::information(this, this->windowTitle(), tr("There is no VM configuration data of another pool on the selected Storage Repositories."));
    return !this->m_pools.isEmpty() && !this->m_connectionLost;
}

// ---------------------------------------------------------------------------------------------------------------------
// Select vApps & VMs

void DrFailoverWizard::populateAppliances()
{
    QTreeWidget* tree = this->ui->applianceTree;
    const QSignalBlocker blocker(tree);
    tree->clear();
    for (const DrPoolMetadata& metadata : this->m_pools)
    {
        const bool current = metadata.poolUuid == this->m_pool->GetUUID();
        auto* pool = new QTreeWidgetItem(tree, {current ? tr("%1 (Current pool)").arg(metadata.poolName) : metadata.poolName});
        pool->setIcon(0, QIcon(":/tree-icons/pool.png"));
        for (const DrObject& object : metadata.GetRecoverables())
        {
            auto* item = new QTreeWidgetItem(pool, {object.name});
            item->setIcon(0, QIcon(object.isAppliance ? ":/tree-icons/vm_generic.png" : ":/tree-icons/vm_generic.png"));
            item->setData(0, Qt::UserRole, object.ref);
            item->setCheckState(0, Qt::Unchecked);
            for (const DrObject& vm : object.isAppliance ? metadata.GetApplianceVMs(object) : QList<DrObject>())
                (new QTreeWidgetItem(item, {vm.name}))->setIcon(0, QIcon(":/tree-icons/vm_generic.png"));
        }
        pool->setExpanded(true);
        pool->setDisabled(current);
    }
    this->updateAppliancesPage();
}

QList<DrPoolMetadata> DrFailoverWizard::selection() const
{
    QList<DrPoolMetadata> result;
    for (int i = 0; i < this->ui->applianceTree->topLevelItemCount(); ++i)
    {
        const QTreeWidgetItem* pool = this->ui->applianceTree->topLevelItem(i);
        QStringList refs;
        for (int j = 0; j < pool->childCount(); ++j)
        {
            if (pool->child(j)->checkState(0) == Qt::Checked)
                refs.append(pool->child(j)->data(0, Qt::UserRole).toString());
        }
        if (refs.isEmpty())
            continue;

        const DrPoolMetadata& all = this->m_pools.at(i);
        DrPoolMetadata selected = all;
        selected.appliances.clear();
        selected.vms.clear();
        for (const DrObject& object : all.GetRecoverables())
        {
            if (!refs.contains(object.ref))
                continue;
            if (object.isAppliance)
            {
                selected.appliances.append(object);
                selected.vms += all.GetApplianceVMs(object);
            } else
            {
                selected.vms.append(object);
            }
        }
        result.append(selected);
    }
    return result;
}

void DrFailoverWizard::updateAppliancesPage()
{
    int ticked = 0, total = 0;
    for (int i = 0; i < this->ui->applianceTree->topLevelItemCount(); ++i)
    {
        const QTreeWidgetItem* pool = this->ui->applianceTree->topLevelItem(i);
        for (int j = 0; j < pool->childCount() && !pool->isDisabled(); ++j)
        {
            ++total;
            ticked += pool->child(j)->checkState(0) == Qt::Checked;
        }
    }
    this->ui->selectAllVmsButton->setEnabled(ticked < total);
    this->ui->clearAllVmsButton->setEnabled(ticked > 0);
    this->ui->pageAppliances->SetComplete(ticked > 0);
}

// ---------------------------------------------------------------------------------------------------------------------
// Pre-checks

void DrFailoverWizard::runPrechecks()
{
    if (this->m_precheck)
        this->m_precheck->Cancel();
    this->m_checks.clear();
    this->showPrechecks();

    auto* precheck = new DrPrecheckAction(this->m_connection, this->m_type, this->m_selection);
    this->m_precheck = precheck;
    this->ui->labelPrecheckStatus->setText(tr("Running pre-checks..."));
    this->ui->labelPrecheckResult->clear();
    this->ui->precheckProgress->setValue(0);
    this->ui->precheckProgress->show();
    this->ui->checkAgainButton->setEnabled(false);
    connect(precheck, &AsyncOperation::progressChanged, this->ui->precheckProgress, &QProgressBar::setValue, Qt::QueuedConnection);
    connect(precheck, &AsyncOperation::descriptionChanged, this->ui->labelPrecheckStatus, &QLabel::setText, Qt::QueuedConnection);
    connect(precheck, &AsyncOperation::ended, this, [this, precheck]()
    {
        if (this->m_precheck != precheck)
            return;
        this->m_precheck.clear();
        this->ui->precheckProgress->hide();
        this->ui->labelPrecheckStatus->clear();
        this->ui->checkAgainButton->setEnabled(true);
        if (precheck->IsCompleted())
        {
            this->m_checks = precheck->GetResults();
            this->showPrechecks();
        } else
        {
            this->ui->labelPrecheckResult->setText(tr("The pre-checks could not be completed: %1").arg(precheck->GetErrorMessage()));
        }
    }, Qt::QueuedConnection);
    connect(precheck, &AsyncOperation::ended, precheck, &QObject::deleteLater, Qt::QueuedConnection);
    precheck->RunAsync();
}

void DrFailoverWizard::showPrechecks()
{
    QTreeWidget* tree = this->ui->precheckTree;
    tree->clear();
    this->ui->resolveAllButton->setEnabled(false);
    this->ui->pagePrecheck->SetComplete(false);
    if (this->m_checks.isEmpty())
        return;

    QStringList groups;
    int problems = 0, fixable = 0, replaced = 0;
    for (const DrCheckResult& check : this->m_checks)
    {
        if (!groups.contains(check.group))
            groups.append(check.group);
        problems += check.IsProblem();
        fixable += check.IsFixable();
        replaced += check.problem == DrCheckResult::WillBeReplaced;
    }

    for (int i = 0; i < groups.size(); ++i)
    {
        auto* header = new QTreeWidgetItem(tree, {tr("Pre-check %1 of %2: %3").arg(i + 1).arg(groups.size()).arg(groups.at(i))});
        QFont font = header->font(0);
        font.setBold(true);
        header->setFont(0, font);
        header->setExpanded(true);
        for (const DrCheckResult& check : this->m_checks)
        {
            if (check.group != groups.at(i) || (check.problem == DrCheckResult::None && this->ui->hideSuccessfulCheckBox->isChecked()))
                continue;
            const QString text = QString("%1: %2").arg(check.title, check.problem == DrCheckResult::None ? tr("OK") : check.text);
            auto* item = new QTreeWidgetItem(header, {text});
            item->setToolTip(0, text);
            item->setIcon(0, check.IsProblem() ? IconManager::instance().GetErrorIcon()
                             : check.problem == DrCheckResult::None ? IconManager::instance().GetSuccessIcon() : QIcon(":/icons/alert-warning.png"));
            if (!check.IsFixable())
                continue;
            auto* link = new QLabel(QString("<a href=\"#\">%1</a>").arg(solutionText(check).toHtmlEscaped()));
            link->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard);
            // The label is gone once the checks run again
            connect(link, &QLabel::linkActivated, this, [this, check]() { this->solve({check}); }, Qt::QueuedConnection);
            tree->setItemWidget(item, 1, link);
        }
    }

    this->ui->resolveAllButton->setEnabled(problems > 0 && problems == fixable);
    QString result = problems > 0
        ? tr("You need to resolve the issues found during pre-checks before you can continue.")
        : this->m_type == DrWizardType::Failover ? tr("Click Fail Over to begin recovery of the selected vApps and VMs.")
        : this->m_type == DrWizardType::Failback ? tr("Click Fail Back to begin recovery of the selected vApps and VMs to your primary data site.")
                                                 : tr("Click Fail Over to begin the test recovery of the selected vApps and VMs.");
    if (replaced > 0)
    {
        // In the list, this can be too long to be seen as a whole
        result += "<br><b>" + (this->m_type == DrWizardType::DryRun
            ? tr("The vApps and VMs that already exist on this pool will be replaced, and deleted at the end of the test.")
            : tr("The vApps and VMs that already exist on this pool will be replaced.")) + "</b>";
    }
    this->ui->labelPrecheckResult->setText(result);
    this->ui->pagePrecheck->SetComplete(problems == 0);
}

void DrFailoverWizard::solve(const QList<DrCheckResult>& problems)
{
    if (this->m_precheck)
        return;
    for (const DrCheckResult& problem : problems)
    {
        if (!this->solveOne(problem))
            break;
    }
    if (this->m_connectionLost)
        return;

    // The events with the changes come a bit later than the results
    this->ui->pagePrecheck->SetComplete(false);
    this->ui->precheckTree->clear();
    this->ui->resolveAllButton->setEnabled(false);
    this->ui->checkAgainButton->setEnabled(false);
    this->ui->labelPrecheckStatus->setText(tr("Running pre-checks..."));
    QTimer::singleShot(1000, this, [this]()
    {
        if (this->currentId() == Page_Precheck && !this->m_precheck && !this->m_connectionLost)
            this->runPrechecks();
    });
}

bool DrFailoverWizard::solveOne(const DrCheckResult& problem)
{
    if (!problem.connection)
        return false;

    switch (problem.problem)
    {
        case DrCheckResult::HaEnabled:
        {
            // Turned on again with the same settings in the end
            QStringList srs;
            for (const QString& vdiRef : this->m_pool->HAStatefiles())
            {
                const QSharedPointer<VDI> vdi = this->m_connection->GetCache()->ResolveObject<VDI>(vdiRef);
                if (vdi && !srs.contains(vdi->SRRef()))
                    srs.append(vdi->SRRef());
            }
            if (srs.isEmpty() && QMessageBox::question(this, this->windowTitle(),
                    tr("It is not known which storage HA uses for its heartbeat, so the wizard can't turn HA on again at the end. You have to do that yourself.\n\nDo you want to turn HA off?"),
                    QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
                return false;
            if (this->m_connectionLost)
                return false;
            const qint64 failuresToTolerate = this->m_pool->HAHostFailuresToTolerate();
            auto* action = new DisableHAAction(this->m_pool);
            const bool succeeded = this->run(action, false);
            if (action->IsCompleted())
            {
                this->m_haHeartbeatSrs = srs;
                this->m_haFailuresToTolerate = failuresToTolerate;
                this->m_haTurnedOff = !srs.isEmpty();
            }
            action->deleteLater();
            return succeeded;
        }
        case DrCheckResult::Running:
            return this->shutDown(problem);
        case DrCheckResult::NewerExists:
        {
            QStringList names;
            for (const QString& ref : problem.vmRefs)
            {
                const QSharedPointer<VM> vm = problem.connection->GetCache()->ResolveObject<VM>(ref);
                names.append(vm ? vm->GetName() : ref);
            }
            const QString question = (names.size() == 1 ? tr("Are you sure you want to delete VM '%1' from '%2'?") : tr("Are you sure you want to delete these VMs from '%2'?\n\n%1"))
                .arg(names.join('\n'), this->m_pool->GetName());
            if (QMessageBox::question(this, this->windowTitle(), question + "\n\n" + tr("Their disks are not deleted."), QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes
                || this->m_connectionLost)
                return false;
            auto* action = new DrDestroyVmsAction(problem.connection, problem.vmUuids, QStringList());
            const bool succeeded = this->run(action, false);
            action->deleteLater();
            return succeeded;
        }
        case DrCheckResult::StorageMissing:
        case DrCheckResult::StorageDetached:
            for (const DrMissingSr& sr : problem.missingSrs)
            {
                if (!this->attachMissingSr(sr))
                    return false;
            }
            return true;
        default:
            return false;
    }
}

bool DrFailoverWizard::shutDown(const DrCheckResult& problem)
{
    XenCache* cache = problem.connection->GetCache();
    QList<AsyncOperation*> actions;
    QStringList vmRefs = problem.vmRefs;
    const QSharedPointer<VMAppliance> appliance = cache->ResolveObject<VMAppliance>(problem.applianceRef);
    if (appliance)
    {
        QStringList others, names;
        for (const QString& ref : appliance->GetFateSharingVMs())
        {
            const QSharedPointer<VM> vm = cache->ResolveObject<VM>(ref);
            if (!vm || vm->IsControlDomain())
                continue;
            others.append(ref);
            names.append(vm->GetName());
        }
        if (!others.isEmpty())
        {
            const auto answer = QMessageBox::question(this, this->windowTitle(),
                tr("These VMs are not in vApp '%1', but they use the same storage:\n\n%2\n\nDo you want to shut them down, too?").arg(appliance->GetName(), names.join('\n')),
                QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel, QMessageBox::No);
            if (answer == QMessageBox::Cancel || this->m_connectionLost || !problem.connection)
                return false;
            if (answer == QMessageBox::Yes)
                vmRefs += others;
        }
        if (problem.hardShutdown)
            actions.append(new HardShutDownApplianceAction(problem.connection, problem.applianceRef));
        else
            actions.append(new ShutDownApplianceAction(problem.connection, problem.applianceRef));
    }
    for (const QString& ref : vmRefs)
    {
        const QSharedPointer<VM> vm = cache->ResolveObject<VM>(ref);
        if (vm && !(appliance && vm->ApplianceRef() == problem.applianceRef))
            actions.append(shutDownVm(vm, problem.hardShutdown));
    }
    if (actions.isEmpty())
        return true;

    AsyncOperation* action = actions.size() == 1 ? actions.first()
        : new MultipleAction(problem.connection, tr("Shutting down"), tr("Shutting down"), tr("Shut down"), actions);
    const bool succeeded = this->run(action, true);
    action->deleteLater();
    return succeeded;
}

bool DrFailoverWizard::attachMissingSr(const DrMissingSr& missing)
{
    const QSharedPointer<SR> known = findSr(this->m_connection, missing.uuid);
    if (known) // By now, if another VM needs it, too
        return !known->IsBroken() || this->attachKnownSr(known);

    DrDevice device{missing.type, missing.deviceConfig, {{missing.uuid, missing.name, QString(), false}}};
    if (missing.deviceConfig.isEmpty() && missing.type == "lvmoiscsi")
    {
        // The mirror is on another target than the original
        IscsiDeviceConfigDialog dialog(this->m_connection, this);
        dialog.setWindowTitle(tr("Attach SR '%1'").arg(missing.name));
        if (dialog.exec() != QDialog::Accepted || this->m_connectionLost)
            return false;
        device.deviceConfig = dialog.GetDeviceConfig();
    }
    if (!device.deviceConfig.isEmpty())
    {
        const int before = this->m_introducedSrs.size();
        if (!this->attachDevice(device))
            return false;
        if (this->m_introducedSrs.size() > before)
            return true;
        QMessageBox::warning(this, this->windowTitle(), tr("SR '%1' was not found on this device.").arg(missing.name));
        return false;
    }

    static const QHash<QString, SRType> types = {{"nfs", SRType::NFS}, {"smb", SRType::CIFS}, {"lvmofcoe", SRType::FCoE}, {"lvmohba", SRType::HBA}, {"iso", SRType::NFS_ISO}};
    NewSRWizard wizard(this->m_connection, MainWindow::instance());
    if (types.contains(missing.type))
        wizard.SetInitialSrType(types.value(missing.type), missing.type != "iso");
    if (wizard.exec() != QDialog::Accepted || this->m_connectionLost)
        return false;
    const QSharedPointer<SR> attached = findSr(this->m_connection, missing.uuid);
    if (attached)
        this->m_introducedSrs.append(attached->OpaqueRef()); // Only a test takes it back
    return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Progress

void DrFailoverWizard::startRecovery()
{
    QTableWidget* table = this->ui->recoverTable;
    const auto addRow = [table](const QString& task, const QString& from)
    {
        const int row = table->rowCount();
        table->insertRow(row);
        table->setItem(row, 0, new QTableWidgetItem(task));
        table->setItem(row, 1, new QTableWidgetItem(from));
        table->setItem(row, 2, new QTableWidgetItem(tr("Pending")));
    };
    for (const DrPoolMetadata& metadata : this->m_selection)
    {
        for (const DrObject& object : metadata.GetRecoverables())
            addRow(tr("Recover %1").arg(object.GetTitle()), metadata.poolName);
    }
    if (!this->ui->radioDoNotStart->isChecked())
        addRow(tr("Start VMs and vApps"), QString());

    this->ui->recoverProgress->setRange(0, table->rowCount());
    this->ui->recoverProgress->setValue(0);
    this->ui->labelOverall->setText(tr("Overall progress: %1 of %2 tasks completed").arg(0).arg(table->rowCount()));
    this->reportStart();
    this->recoverNextPool();
}

void DrFailoverWizard::setRow(int row, const QString& status, const QIcon& icon)
{
    QTableWidgetItem* item = this->ui->recoverTable->item(row, 2);
    item->setText(status);
    item->setToolTip(status);
    item->setIcon(icon);
    this->ui->recoverTable->scrollToItem(item);
}

void DrFailoverWizard::rowEnded(int row, const QString& error)
{
    ++this->m_rowsEnded;
    if (error.isEmpty())
    {
        this->setRow(row, tr("Completed"), IconManager::instance().GetSuccessIcon());
    } else
    {
        ++this->m_rowsFailed;
        this->setRow(row, tr("Failed: %1").arg(error), IconManager::instance().GetErrorIcon());
    }
    this->reportResult(this->ui->recoverTable->item(row, 0)->text(), error);
    this->ui->recoverProgress->setValue(this->m_rowsEnded);
    this->ui->labelOverall->setText(tr("Overall progress: %1 of %2 tasks completed").arg(this->m_rowsEnded).arg(this->ui->recoverTable->rowCount()));
}

void DrFailoverWizard::recoverNextPool()
{
    if (this->m_nextPool >= this->m_selection.size())
    {
        this->startRecovered();
        return;
    }

    const DrPoolMetadata metadata = this->m_selection.at(this->m_nextPool++);
    const QList<DrObject> objects = metadata.GetRecoverables();
    const int firstRow = this->m_nextRow;
    this->m_nextRow += objects.size();
    if (this->m_recoveryCancelled)
    {
        for (int i = 0; i < objects.size(); ++i)
            this->rowEnded(firstRow + i, tr("Cancelled"));
        this->recoverNextPool();
        return;
    }

    const auto indexOf = [objects](const QString& ref)
    {
        for (int i = 0; i < objects.size(); ++i)
        {
            if (objects.at(i).ref == ref)
                return i;
        }
        return -1;
    };
    auto* action = new DrRecoverAction(this->m_connection, metadata);
    this->m_recovery = action;
    connect(action, &DrRecoverAction::ObjectStarted, this, [this, firstRow, indexOf](const QString& ref)
    {
        this->setRow(firstRow + indexOf(ref), tr("Working"), IconManager::instance().GetInProgressIcon());
    }, Qt::QueuedConnection);
    connect(action, &DrRecoverAction::ObjectFinished, this, [this, firstRow, indexOf, objects](const QString& ref, const QString& error)
    {
        const int index = indexOf(ref);
        this->rowEnded(firstRow + index, error);
        if (error.isEmpty())
            (objects.at(index).isAppliance ? this->m_recoveredAppliances : this->m_recoveredVms).append(objects.at(index).uuid);
    }, Qt::QueuedConnection);
    connect(action, &AsyncOperation::ended, this, [this, action]()
    {
        this->m_recovery.clear();
        // It didn't get to all of them if it was cancelled, or if there was no access to the configuration at all
        while (this->m_rowsEnded < this->m_nextRow)
            this->rowEnded(this->m_rowsEnded, action->IsCancelled() ? tr("Cancelled") : action->GetErrorMessage());
        this->recoverNextPool();
    }, Qt::QueuedConnection);
    connect(action, &AsyncOperation::ended, action, &QObject::deleteLater, Qt::QueuedConnection);
    action->RunAsync();
}

void DrFailoverWizard::startRecovered()
{
    const int row = this->m_nextRow;
    if (row >= this->ui->recoverTable->rowCount())
    {
        this->finishRecovery();
        return;
    }
    const bool nothing = this->m_recoveredVms.isEmpty() && this->m_recoveredAppliances.isEmpty();
    if (this->m_recoveryCancelled || nothing)
    {
        this->rowEnded(row, this->m_recoveryCancelled ? tr("Cancelled") : tr("There are no VMs or vApps to start"));
        this->finishRecovery();
        return;
    }

    this->setRow(row, tr("Working"), IconManager::instance().GetInProgressIcon());
    auto* action = new DrStartAction(this->m_connection, this->m_recoveredVms, this->m_recoveredAppliances, this->ui->radioPaused->isChecked(),
                                     VMOperationHelpers::HAInvalidConfigCallback(MainWindow::instance()),
                                     VMOperationHelpers::StartDiagnosisCallback(MainWindow::instance()));
    this->m_recovery = action;
    connect(action, &AsyncOperation::ended, this, [this, action, row]()
    {
        this->m_recovery.clear();
        this->rowEnded(row, action->IsCompleted() ? QString() : action->IsCancelled() ? tr("Cancelled") : action->GetErrorMessage());
        this->finishRecovery();
    }, Qt::QueuedConnection);
    connect(action, &AsyncOperation::ended, action, &QObject::deleteLater, Qt::QueuedConnection);
    action->RunAsync();
}

void DrFailoverWizard::finishRecovery()
{
    const bool dryRun = this->m_type == DrWizardType::DryRun;
    QString text = (dryRun ? tr("Test failover to pool '%1' has ended.") : this->m_type == DrWizardType::Failback ? tr("Failback to pool '%1' has ended.") : tr("Failover to pool '%1' has ended."))
        .arg(this->m_pool->GetName());
    if (this->m_rowsFailed > 0)
        text += " <b>" + tr("%1 of %2 tasks failed.").arg(this->m_rowsFailed).arg(this->ui->recoverTable->rowCount()) + "</b>";
    text += "<br><br>" + (dryRun ? tr("Click Next to remove the vApps and VMs that were failed over and to see the summary report.") : tr("Click Next to see the summary report."));
    this->ui->labelRecover->setText(text);
    this->ui->pageRecover->SetComplete(true);
}

// ---------------------------------------------------------------------------------------------------------------------
// Summary

void DrFailoverWizard::report(const QString& line, int indent)
{
    this->m_report.append(indent > 0 ? QString(indent * 2, ' ') + QString::fromUtf8("• ") + line : line);
}

void DrFailoverWizard::reportResult(const QString& title, const QString& error)
{
    this->report(error.isEmpty() ? tr("%1 - Succeeded").arg(title) : tr("%1 - Failed: %2").arg(title, error), 1);
}

void DrFailoverWizard::reportStart()
{
    this->report(this->windowTitle());
    this->report(tr("Selected SRs:"));
    for (int row = 0; row < this->ui->srTable->rowCount(); ++row)
    {
        if (this->ui->srTable->item(row, 0)->checkState() == Qt::Checked)
            this->report(this->ui->srTable->item(row, 0)->text(), 1);
    }
    this->report(tr("Selected VMs and vApps, grouped by pool:"));
    for (const DrPoolMetadata& metadata : this->m_selection)
    {
        this->report(metadata.poolName, 1);
        for (const DrObject& object : metadata.GetRecoverables())
        {
            this->report(object.name, 2);
            for (const DrObject& vm : object.isAppliance ? metadata.GetApplianceVMs(object) : QList<DrObject>())
                this->report(vm.name, 3);
        }
    }
    const QRadioButton* powerState = this->ui->radioStart->isChecked() ? this->ui->radioStart : this->ui->radioPaused->isChecked() ? this->ui->radioPaused : this->ui->radioDoNotStart;
    this->report(tr("Power state after recovery: %1").arg(powerState->text().remove('&')));

    QStringList srNames;
    for (const QString& ref : this->m_introducedSrs)
    {
        const QSharedPointer<SR> sr = this->m_connection->GetCache()->ResolveObject<SR>(ref);
        if (sr)
            srNames.append(sr->GetName());
    }
    this->report(tr("SRs introduced during this wizard: %1").arg(srNames.isEmpty() ? tr("None") : srNames.join(", ")));

    QStringList warnings;
    for (const DrCheckResult& check : this->m_checks)
    {
        if (check.problem == DrCheckResult::WillBeReplaced)
            warnings.append(QString("%1: %2").arg(check.title, check.text));
    }
    this->report(tr("Warnings: %1").arg(warnings.isEmpty() ? tr("None") : QString()).trimmed());
    for (const QString& warning : warnings)
        this->report(warning, 1);

    this->report(QString());
    this->report(QString("%1 - %2").arg(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"), tr("Recovery process started")));
}

void DrFailoverWizard::runForReport(AsyncOperation* action)
{
    if (!this->m_connectionLost)
    {
        this->run(action, false);
        this->reportResult(action->GetTitle(), action->IsCompleted() ? QString() : action->GetErrorMessage());
    }
    action->deleteLater();
}

void DrFailoverWizard::cleanUp()
{
    if (this->m_cleanedUp)
        return;
    this->m_cleanedUp = true;

    this->report(QString());
    if (!this->m_tasks.isEmpty())
        this->report(tr("DR cleanup"));
    // The server detaches what it attached for this, but not what a recovered VM uses
    for (const Task& task : this->m_tasks)
        this->runForReport(new DrTaskDestroyAction(this->m_connection, task.ref, task.srNames));

    const bool recovered = !this->m_recoveredVms.isEmpty() || !this->m_recoveredAppliances.isEmpty();
    if (this->m_type == DrWizardType::DryRun && (recovered || !this->m_introducedSrs.isEmpty()))
    {
        this->report(tr("Test Failover cleanup"));
        if (recovered)
            this->runForReport(new DrDestroyVmsAction(this->m_connection, this->m_recoveredVms, this->m_recoveredAppliances));
        if (!this->m_introducedSrs.isEmpty())
            this->runForReport(new DrForgetSrsAction(this->m_connection, this->m_introducedSrs));
        if (this->m_rowsFailed > 0)
            this->report(tr("Something could not be recovered or started. Check whether parts of it were left behind on pool '%1'.").arg(this->m_pool->GetName()), 1);
    }

    if (this->m_haTurnedOff && !this->m_pool->HAEnabled())
    {
        this->report(tr("Revert pre-check actions"));
        this->runForReport(new EnableHAAction(this->m_pool, this->m_haHeartbeatSrs, this->m_haFailuresToTolerate));
    }
}

void DrFailoverWizard::reject()
{
    if (!this->m_connectionLost)
    {
        if (this->m_recovery)
        {
            // Closes only in a second step, so that the user sees what has been recovered until now
            if (QMessageBox::question(this, this->windowTitle(), tr("The recovery is still in progress. Do you want to cancel it?"),
                                      QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes && this->m_recovery)
            {
                this->m_recoveryCancelled = true;
                this->m_recovery->Cancel();
            }
            return;
        }
        this->cleanUp();
    }
    QWizard::reject();
}
