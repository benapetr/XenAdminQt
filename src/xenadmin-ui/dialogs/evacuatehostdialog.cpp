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

#include "evacuatehostdialog.h"
#include "ui_evacuatehostdialog.h"
#include "../commands/host/hostntolprompt.h"
#include "../iconmanager.h"
#include "xenlib/utils/misc.h"
#include "xenlib/xen/actions/delegatedasyncoperation.h"
#include "xenlib/xen/actions/host/evacuatehostaction.h"
#include "xenlib/xen/actions/vm/changevmisoaction.h"
#include "xenlib/xen/actions/vm/vmshutdownaction.h"
#include "xenlib/xen/failure.h"
#include "xenlib/xen/host.h"
#include "xenlib/xen/network/connection.h"
#include "xenlib/xen/pool.h"
#include "xenlib/xen/session.h"
#include "xenlib/xen/sr.h"
#include "xenlib/xen/vbd.h"
#include "xenlib/xen/vm.h"
#include "xenlib/xen/vmguestmetrics.h"
#include "xenlib/xen/xenapi/xenapi_Host.h"
#include "xenlib/xencache.h"
#include <QApplication>
#include <QHeaderView>
#include <QTimer>
#include <algorithm>
#include <memory>

QHash<QString, QPointer<EvacuateHostDialog>> EvacuateHostDialog::s_openDialogs;

namespace
{
    bool hasEnded(const AsyncOperation* operation)
    {
        return operation->GetState() > AsyncOperation::Running;
    }

    QSharedPointer<VMGuestMetrics> guestMetrics(const QSharedPointer<VM>& vm)
    {
        return vm->GetCache() ? vm->GetCache()->ResolveObject<VMGuestMetrics>(XenObjectType::VMGuestMetrics, vm->GetGuestMetricsRef())
                              : QSharedPointer<VMGuestMetrics>();
    }
}

QString EvacuateHostDialog::key(const QSharedPointer<Host>& host)
{
    return QString::number(reinterpret_cast<quintptr>(host->GetConnection())) + QLatin1Char('/') + host->OpaqueRef();
}

bool EvacuateHostDialog::IsOpenFor(const QSharedPointer<Host>& host)
{
    return host && s_openDialogs.value(key(host));
}

EvacuateHostDialog* EvacuateHostDialog::ShowForHost(const QSharedPointer<Host>& host, const AsyncOperation::ElevatedLogin& login, QWidget* parent)
{
    if (!host || !host->GetCache())
        return nullptr;

    QPointer<EvacuateHostDialog> dialog = s_openDialogs.value(key(host));
    if (!dialog)
    {
        // A modal dialog would block it otherwise
        QWidget* modal = QApplication::activeModalWidget();
        dialog = new EvacuateHostDialog(host, login, modal ? modal : parent);
        s_openDialogs.insert(key(host), dialog);
    }
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
    return dialog;
}

QStringList EvacuateHostDialog::RbacMethods()
{
    return {
        // To write down which VMs run here
        "host.remove_from_other_config",
        "host.add_to_other_config",
        // EvacuateHostAction
        "host.disable",
        "host.evacuate",
        "host.enable",
        "pool.designate_new_master",
        "pool.ha_compute_hypothetical_max_host_failures_to_tolerate",
        "pool.set_ha_host_failures_to_tolerate",
        // The VMs that can't be migrated
        "vm.suspend",
        "vm.hard_shutdown",
        "vbd.eject",
    };
}

EvacuateHostDialog::EvacuateHostDialog(const QSharedPointer<Host>& host, const AsyncOperation::ElevatedLogin& login, QWidget* parent)
    : QDialog(parent), ui(new Ui::EvacuateHostDialog), m_host(host), m_pool(host->GetPoolOfOne()), m_login(login)
{
    this->ui->setupUi(this);
    this->setAttribute(Qt::WA_DeleteOnClose);
    this->setWindowTitle(this->windowTitle().arg(host->GetName()));

    this->m_chooseCoordinator = host->IsMaster() && host->GetCache()->Count(XenObjectType::Host) > 1;
    this->ui->coordinatorPanel->setVisible(this->m_chooseCoordinator);
    this->ui->coordinatorWarningLabel->hide();
    this->ui->progressBar->hide();
    this->ui->vmTree->header()->setStretchLastSection(true);
    this->ui->vmTree->header()->resizeSection(0, 230);

    connect(this->ui->checkAgainButton, &QPushButton::clicked, this, [this]()
    {
        this->m_failure.clear();
        this->rebuild();
    });
    connect(this->ui->enterButton, &QPushButton::clicked, this, &EvacuateHostDialog::evacuate);
    connect(this->ui->cancelButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(this->ui->vmTree, &QTreeWidget::itemClicked, this, &EvacuateHostDialog::solve);
    // With the keyboard
    connect(this->ui->vmTree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem* item) { this->solve(item, 1); });
    connect(host->GetCache(), &XenCache::itemChanged, this, &EvacuateHostDialog::onCacheItemChanged);
    connect(host->GetConnection(), &XenConnection::BeforeConnectionEnd, this, [this]()
    {
        // The pool may be changing its coordinator, as it was told to: nothing is to be cancelled then
        this->m_disconnected = true;
        this->close();
    });

    this->rebuild();
}

EvacuateHostDialog::~EvacuateHostDialog()
{
    if (!this->m_disconnected)
    {
        QList<QPointer<AsyncOperation>> operations = this->m_solving.values();
        operations << this->m_scan << this->m_evacuation;
        for (const QPointer<AsyncOperation>& operation : std::as_const(operations))
        {
            if (!operation)
                continue;
            operation->disconnect(this);
            if (!hasEnded(operation))
                operation->Cancel();
        }
    }

    // Not used for anything; it has to be logged out nevertheless
    if (!this->m_login.sessionId.isEmpty())
    {
        DelegatedAsyncOperation* logout = new DelegatedAsyncOperation(this->m_host->GetConnection(), tr("Logging out"), QString(), true, [](DelegatedAsyncOperation*) {});
        logout->SetElevatedLogin(this->m_login);
        logout->RunAsync(true);
    }
    delete this->ui;
}

void EvacuateHostDialog::run(AsyncOperation* operation, const std::function<void(AsyncOperation*)>& whenEnded)
{
    if (!this->m_login.username.isEmpty())
    {
        operation->SetElevatedLogin(this->m_login);
        // The session of the elevation dialog can be used once
        this->m_login.sessionId.clear();
    }
    if (whenEnded)
    {
        connect(operation, &AsyncOperation::completed, this, [operation, whenEnded]() { whenEnded(operation); });
        connect(operation, &AsyncOperation::cancelled, this, [operation, whenEnded]() { whenEnded(operation); });
        connect(operation, &AsyncOperation::failed, this, [operation, whenEnded]() { whenEnded(operation); });
    }
    operation->RunAsync(true);
}

bool EvacuateHostDialog::isEvacuating() const
{
    return this->m_evacuation && !hasEnded(this->m_evacuation);
}

// ---- The scan -----------------------------------------------------------------------------------------------------

void EvacuateHostDialog::rebuild()
{
    if (this->m_scan || this->isEvacuating())
    {
        this->m_rebuildRequired = true;
        return;
    }
    this->m_rebuildRequired = false;
    this->m_fingerprint = this->fingerprint();

    this->m_rows.clear();
    this->ui->vmTree->clear();
    this->showStatus(tr("Scanning VMs..."), false);
    this->ui->progressBar->setRange(0, 0);
    this->ui->progressBar->show();

    // To be able to bring them back
    const QSharedPointer<Host> host = this->m_host;
    DelegatedAsyncOperation* save = new DelegatedAsyncOperation(host->GetConnection(), tr("Saving VM properties"), tr("Saving configuration..."), true,
                                                                [host](DelegatedAsyncOperation* self) { host->SaveEvacuatedVMs(self->GetSession()); });
    save->AddApiMethodToRoleCheck("host.remove_from_other_config");
    save->AddApiMethodToRoleCheck("host.add_to_other_config");
    this->run(save, nullptr);

    const auto reasons = std::make_shared<QHash<QString, QStringList>>();
    DelegatedAsyncOperation* scan = new DelegatedAsyncOperation(host->GetConnection(), tr("Scanning VMs"), tr("Scanning VMs..."), true,
        [host, reasons](DelegatedAsyncOperation* self)
        {
            *reasons = XenAPI::Host::get_vms_which_prevent_evacuation(self->GetSession(), host->OpaqueRef());
        });
    this->m_scan = scan;
    this->updateButtons();
    this->run(scan, [this, reasons](AsyncOperation* operation)
    {
        this->m_scan = nullptr;
        this->ui->progressBar->hide();
        if (operation->GetState() == AsyncOperation::Completed)
        {
            this->showStatus(this->m_failure, true);
            this->populateVMs(*reasons);
            this->populateHosts();
        } else
        {
            this->showStatus(operation->GetErrorMessage(), true);
        }
        this->updateButtons();
        if (operation->GetState() != AsyncOperation::Completed)
            this->ui->enterButton->setEnabled(false);
        if (this->m_rebuildRequired)
            this->rebuild();
    });
}

void EvacuateHostDialog::populateVMs(const QHash<QString, QStringList>& reasons)
{
    QList<QSharedPointer<VM>> vms;
    for (const QSharedPointer<VM>& vm : this->m_host->GetResidentVMs())
    {
        if (vm && !vm->IsControlDomain() && !vm->IsTemplate())
            vms.append(vm);
    }
    std::sort(vms.begin(), vms.end(), [](const QSharedPointer<VM>& a, const QSharedPointer<VM>& b)
    {
        return Misc::NaturalCompare(a->GetName(), b->GetName()) < 0;
    });

    for (const QSharedPointer<VM>& vm : std::as_const(vms))
    {
        Row row;
        row.vm = vm;
        row.item = new QTreeWidgetItem(this->ui->vmTree, {vm->GetName()});
        row.item->setIcon(0, IconManager::instance().GetIconForObject(vm));
        this->m_rows.append(row);
        this->setSolution(this->m_rows.last(), Solution::None, QString());
    }

    for (auto it = reasons.constBegin(); it != reasons.constEnd(); ++it)
    {
        if (it.value().value(0).trimmed().compare("wlb", Qt::CaseInsensitive) != 0)
            this->showReason(it.value(), it.key());
    }
}

void EvacuateHostDialog::showReason(const QStringList& error, const QString& vmRef)
{
    if (error.isEmpty())
        return;

    const QString code = error.first();
    if (code == Failure::HA_NO_PLAN)
    {
        for (Row& row : this->m_rows)
            this->setSolution(row, this->suspendOrShutDown(row.vm), QString());
        return;
    }

    const bool namesVM = code == Failure::VM_REQUIRES_SR || code == Failure::VM_MISSING_PV_DRIVERS ||
                         code == Failure::HOST_NOT_ENOUGH_FREE_MEMORY || code == Failure::VM_FAILED_SHUTDOWN_ACKNOWLEDGMENT;
    const auto find = [this](const QString& ref)
    {
        return std::find_if(this->m_rows.begin(), this->m_rows.end(), [&ref](const Row& row) { return row.vm->OpaqueRef() == ref; });
    };
    auto row = find(namesVM ? error.value(1) : vmRef);
    if (row == this->m_rows.end() && !vmRef.isEmpty())
        row = find(vmRef);
    if (row == this->m_rows.end())
        return;

    const QString toolTip = Failure(error).message();
    if (code == Failure::VM_REQUIRES_SR)
    {
        const QSharedPointer<SR> sr = this->m_host->GetCache()->ResolveObject<SR>(XenObjectType::SR, error.value(2));
        if (sr && sr->ContentType() == "iso" && row->vm->FindVMCDROM())
            this->setSolution(*row, Solution::EjectCD, tr("This VM uses a local CD."), toolTip);
        else
            this->setSolution(*row, this->suspendOrShutDown(row->vm), tr("This VM uses local storage."), toolTip);
    } else if (code == Failure::VM_MISSING_PV_DRIVERS)
    {
        // 2: out of date, 4: with I/O drivers, so that only the management agent is missing
        const int status = row->vm->GetVirtualizationStatus();
        const QString tools = tr("XCP-ng VM Tools");
        QString text = tr("%1 not installed").arg(tools);
        if (status & 2)
        {
            const QSharedPointer<VMGuestMetrics> metrics = guestMetrics(row->vm);
            const QVariantMap version = metrics ? metrics->GetPVDriversVersion() : QVariantMap();
            text = version.contains("major") && version.contains("minor")
                ? tr("%1 out of date (version %2.%3 installed)").arg(tools, version.value("major").toString(), version.value("minor").toString())
                : tr("%1 out of date").arg(tools);
        } else if ((status & 4) && !(status & 8))
        {
            text = tr("Management Agent not installed");
        }
        this->setSolution(*row, Solution::None, text, toolTip);
    } else
    {
        this->setSolution(*row, this->suspendOrShutDown(row->vm), QString(), toolTip);
    }
}

EvacuateHostDialog::Solution EvacuateHostDialog::suspendOrShutDown(const QSharedPointer<VM>& vm) const
{
    return vm->GetAllowedOperations().contains("suspend") ? Solution::Suspend : Solution::ShutDown;
}

bool EvacuateHostDialog::isSolving(const Row& row) const
{
    const QPointer<AsyncOperation> operation = this->m_solving.value(row.vm->OpaqueRef());
    return operation && !hasEnded(operation);
}

void EvacuateHostDialog::setSolution(Row& row, Solution solution, const QString& text, const QString& toolTip)
{
    QString shown = text;
    if (this->isSolving(row))
    {
        // Not to be done twice
        solution = Solution::None;
        shown = this->m_solving.value(row.vm->OpaqueRef())->GetTitle();
    }

    QString offer;
    switch (solution)
    {
        case Solution::EjectCD:
            offer = tr("Eject the CD");
            break;
        case Solution::Suspend:
            offer = tr("Suspend the VM");
            break;
        case Solution::ShutDown:
            offer = tr("Shut down the VM");
            break;
        case Solution::None:
            break;
    }
    if (!offer.isEmpty())
        shown = shown.isEmpty() ? offer : shown + QLatin1Char(' ') + offer;

    row.solution = solution;
    row.item->setText(1, shown);
    row.item->setToolTip(1, toolTip);
    QFont font = this->ui->vmTree->font();
    font.setUnderline(solution != Solution::None);
    row.item->setFont(1, font);
    row.item->setForeground(1, solution != Solution::None ? QBrush(this->palette().color(QPalette::Link)) : QBrush());
}

void EvacuateHostDialog::solve(QTreeWidgetItem* item, int column)
{
    const auto row = std::find_if(this->m_rows.begin(), this->m_rows.end(), [item](const Row& r) { return r.item == item; });
    if (column != 1 || row == this->m_rows.end() || this->isEvacuating())
        return;

    AsyncOperation* operation = nullptr;
    switch (row->solution)
    {
        case Solution::EjectCD:
            if (const QSharedPointer<VBD> cd = row->vm->FindVMCDROM())
                operation = new ChangeVMISOAction(row->vm, QString(), cd->OpaqueRef());
            break;
        case Solution::Suspend:
            operation = new VMSuspendAction(row->vm);
            break;
        case Solution::ShutDown:
            operation = new VMHardShutdown(row->vm);
            break;
        case Solution::None:
            break;
    }
    if (!operation)
        return;

    this->m_solving.insert(row->vm->OpaqueRef(), operation);
    this->setSolution(*row, Solution::None, QString());
    this->updateButtons();
    this->run(operation, [this](AsyncOperation*) { this->rebuild(); });
}

// ---- The new coordinator ------------------------------------------------------------------------------------------

void EvacuateHostDialog::populateHosts()
{
    if (!this->m_chooseCoordinator)
        return;

    QList<QSharedPointer<Host>> hosts;
    for (const QSharedPointer<Host>& host : this->m_host->GetCache()->GetAll<Host>(XenObjectType::Host))
    {
        if (host && host->OpaqueRef() != this->m_host->OpaqueRef() && host->IsEnabled() && host->IsLive())
            hosts.append(host);
    }
    std::sort(hosts.begin(), hosts.end(), [](const QSharedPointer<Host>& a, const QSharedPointer<Host>& b)
    {
        return Misc::NaturalCompare(a->GetName(), b->GetName()) < 0;
    });

    const QString selected = this->ui->coordinatorCombo->currentData().toString();
    this->ui->coordinatorCombo->clear();
    for (const QSharedPointer<Host>& host : std::as_const(hosts))
        this->ui->coordinatorCombo->addItem(IconManager::instance().GetIconForObject(host), host->GetName(), host->OpaqueRef());
    this->ui->coordinatorCombo->setCurrentIndex(hosts.isEmpty() ? -1 : qMax(0, this->ui->coordinatorCombo->findData(selected)));
    this->updateCoordinatorState();
}

void EvacuateHostDialog::updateCoordinatorState()
{
    if (!this->m_chooseCoordinator || !this->m_pool)
        return;

    const QList<QSharedPointer<Host>> hosts = this->m_host->GetCache()->GetAll<Host>(XenObjectType::Host);
    const bool restricted = std::any_of(hosts.begin(), hosts.end(), [](const QSharedPointer<Host>& host) { return host && host->RestrictPoolSecretRotation(); });
    const bool allowed = restricted || (!this->m_pool->IsPsrPending() && this->m_pool->AllowedOperations().contains("designate_new_master"));

    QString warning;
    if (!allowed)
    {
        const QVariantList operations = this->m_pool->CurrentOperations().values();
        if (this->m_pool->IsPsrPending())
            warning = tr("You cannot nominate a new coordinator while a pool secret rotation is in progress.");
        else if (operations.contains("ha_enable"))
            warning = tr("You cannot nominate a new coordinator while HA is being enabled on the pool.");
        else if (operations.contains("ha_disable"))
            warning = tr("You cannot nominate a new coordinator while HA is being disabled on the pool.");
        else if (operations.contains("cluster_create"))
            warning = tr("You cannot nominate a new coordinator while the pool is in the process of creating a cluster.");
    }
    this->ui->coordinatorCombo->setEnabled(allowed && !this->isEvacuating());
    this->ui->coordinatorWarningLabel->setText(warning);
    this->ui->coordinatorWarningLabel->setVisible(!warning.isEmpty());
}

// ---- Entering maintenance mode ------------------------------------------------------------------------------------

void EvacuateHostDialog::updateButtons()
{
    const bool busy = this->m_scan || this->isEvacuating();
    const bool canMigrate = std::none_of(this->m_rows.begin(), this->m_rows.end(), [this](const Row& row)
    {
        return row.solution != Solution::None || this->isSolving(row);
    });
    const bool hasCoordinator = !this->m_chooseCoordinator || (this->ui->coordinatorCombo->isEnabled() && this->ui->coordinatorCombo->currentIndex() >= 0);
    this->ui->checkAgainButton->setEnabled(!busy);
    this->ui->enterButton->setEnabled(!busy && canMigrate && hasCoordinator);
}

void EvacuateHostDialog::showStatus(const QString& text, bool isError)
{
    this->ui->statusLabel->setText(text);
    this->ui->statusLabel->setVisible(!text.isEmpty());
    this->ui->statusLabel->setStyleSheet(isError ? QStringLiteral("color: #c00000;") : QString());
}

void EvacuateHostDialog::evacuate()
{
    QSharedPointer<Host> coordinator;
    if (this->m_chooseCoordinator)
    {
        coordinator = this->m_host->GetCache()->ResolveObject<Host>(XenObjectType::Host, this->ui->coordinatorCombo->currentData().toString());
        if (!coordinator)
            return;
    }

    EvacuateHostAction* action = new EvacuateHostAction(this->m_host, coordinator,
        HostNtolPrompt::ForOperation(HostNtolPrompt::Operation::EnterMaintenanceMode, this->m_host), HostNtolPrompt::ForEnable());
    this->m_evacuation = action;
    this->m_failure.clear();
    this->ui->progressBar->setRange(0, 100);
    this->ui->progressBar->setValue(0);
    this->ui->progressBar->show();
    this->showStatus(action->GetDescription(), false);
    connect(action, &AsyncOperation::progressChanged, this->ui->progressBar, &QProgressBar::setValue);
    connect(action, &AsyncOperation::descriptionChanged, this, [this](const QString& description) { this->showStatus(description, false); });
    this->updateCoordinatorState();
    this->updateButtons();
    this->run(action, [this](AsyncOperation* operation) { this->onEvacuationEnded(operation); });
}

void EvacuateHostDialog::onEvacuationEnded(AsyncOperation* operation)
{
    this->m_evacuation = nullptr;
    if (operation->GetState() == AsyncOperation::Completed)
    {
        this->accept();
        return;
    }

    this->ui->progressBar->hide();
    const QStringList error = operation->GetErrorDetails();
    if (operation->GetState() == AsyncOperation::Cancelled)
    {
        this->showStatus(tr("Cancelled"), true);
    } else if (error.value(0) == Failure::HOST_NOT_ENOUGH_FREE_MEMORY)
    {
        this->showStatus(tr("There is not enough free memory available on the other servers in the pool to migrate all the running VMs off this server. "
                            "Please suspend some of the VMs."), true);
        this->showReason(error);
    } else if (error.value(0) == Failure::HA_NO_PLAN)
    {
        this->showStatus(tr("There are no other servers available in the pool to migrate the running VMs to. Please suspend the VMs instead."), true);
        this->showReason(error);
    } else
    {
        this->showStatus(operation->GetErrorMessage(), true);
    }

    this->updateCoordinatorState();
    this->updateButtons();
    // Some VMs may have been migrated before it failed
    this->m_failure = this->ui->statusLabel->text();
    if (this->m_rebuildRequired)
        this->rebuild();
}

// ---- Changes on the server ----------------------------------------------------------------------------------------

QStringList EvacuateHostDialog::fingerprint() const
{
    QStringList result{this->m_host->GetName()};
    QStringList vms;
    for (const QSharedPointer<VM>& vm : this->m_host->GetResidentVMs())
    {
        const QSharedPointer<VMGuestMetrics> metrics = guestMetrics(vm);
        const QVariantMap version = metrics ? metrics->GetPVDriversVersion() : QVariantMap();
        vms.append(QString("%1 %2 %3.%4").arg(vm->OpaqueRef()).arg(vm->GetVirtualizationStatus())
                       .arg(version.value("major").toString(), version.value("minor").toString()));
    }
    vms.sort();
    return result + vms;
}

void EvacuateHostDialog::onCacheItemChanged(XenConnection* connection, XenObjectType type, const QString&)
{
    if (connection != this->m_host->GetConnection() || this->m_changesPending)
        return;
    if (type != XenObjectType::Host && type != XenObjectType::VM && type != XenObjectType::Pool &&
        type != XenObjectType::HostMetrics && type != XenObjectType::VMGuestMetrics)
        return;

    // Changes come in bunches
    this->m_changesPending = true;
    QTimer::singleShot(200, this, &EvacuateHostDialog::onCacheSettled);
}

void EvacuateHostDialog::onCacheSettled()
{
    this->m_changesPending = false;
    if (this->m_disconnected)
        return;

    if (this->fingerprint() != this->m_fingerprint)
    {
        this->setWindowTitle(tr("Enter Maintenance Mode - %1").arg(this->m_host->GetName()));
        this->rebuild();
        return;
    }

    for (Row& row : this->m_rows)
    {
        row.item->setText(0, row.vm->GetName());
        row.item->setIcon(0, IconManager::instance().GetIconForObject(row.vm));
    }
    if (!this->m_scan && !this->isEvacuating())
    {
        this->populateHosts();
        this->updateButtons();
    }
}
