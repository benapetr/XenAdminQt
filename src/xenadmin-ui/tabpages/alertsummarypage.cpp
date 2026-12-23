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

#include <QPushButton>
#include <QToolButton>
#include <QMenu>
#include <QLabel>
#include <QDialog>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QCheckBox>
#include <QRadioButton>
#include <QDateEdit>
#include <QDialogButtonBox>
#include <QMessageBox>
#include <QClipboard>
#include <QApplication>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <algorithm>
#include <functional>
#include <QHash>
#include "alertsummarypage.h"
#include "ui_alertsummarypage.h"
#include "../mainwindow.h"
#include "../settingsmanager.h"
#include "../widgets/tableclipboardutils.h"
#include "../commands/pool/haconfigurecommand.h"
#include "../commands/storage/repairsrcommand.h"
#include "../commands/host/certificatecommand.h"
#include "../dialogs/hostpropertiesdialog.h"
#include "../dialogs/vmpropertiesdialog.h"
#include "../dialogs/storagepropertiesdialog.h"
#include "xenlib/alerts/alertmanager.h"
#include "xenlib/alerts/alert.h"
#include "xenlib/alerts/messagealert.h"
#include "xenlib/alerts/alarmmessagealert.h"
#include "xenlib/alerts/certificatealert.h"
#include "xenlib/alerts/iqnalert.h"
#include "xenlib/xen/actions/general/dismissalertsaction.h"
#include "xenlib/xen/network/connection.h"
#include "xenlib/xen/message.h"
#include "xenlib/xencache.h"
#include "xenlib/xen/host.h"
#include "xenlib/xen/pool.h"
#include "xenlib/xen/sr.h"
#include "xenlib/xen/vm.h"

using namespace XenLib;

namespace
{
    // Equivalent of C# Alert.FixLinkText + Alert.FixLinkAction (which live in the GUI
    // assembly in C#; here the alert classes are in xenlib, so the UI resolves them)
    struct AlertFixLink
    {
        QString text;
        std::function<void()> action;

        bool IsValid() const { return !this->text.isEmpty() && this->action; }
    };

    // C# Reference: VM.IsControlDomainZero(out Host)
    QSharedPointer<Host> controlDomainZeroHost(const QSharedPointer<VM>& vm)
    {
        if (!vm || !vm->IsControlDomain())
            return QSharedPointer<Host>();

        QSharedPointer<Host> host = vm->GetResidentOnHost();
        if (!host || !host->IsValid())
            return QSharedPointer<Host>();

        QSharedPointer<VM> dom0 = host->ControlDomainZero();
        if (dom0 && dom0->OpaqueRef() == vm->OpaqueRef())
            return host;

        return QSharedPointer<Host>();
    }

    // C# Reference: AlarmMessageAlert.GetStorage()
    QSharedPointer<SR> resolveAlarmSR(XenConnection* connection, const QString& srUuid)
    {
        if (!connection || srUuid.isEmpty() || !connection->GetCache())
            return QSharedPointer<SR>();

        for (const QSharedPointer<SR>& sr : connection->GetCache()->GetAll<SR>())
        {
            if (sr && sr->IsValid() && sr->GetUUID().startsWith(srUuid))
                return sr;
        }
        return QSharedPointer<SR>();
    }

    // C# Reference: AlarmMessageAlert.FixLinkAction / FixLinkText
    AlertFixLink getAlarmFixLink(AlarmMessageAlert* alarm)
    {
        AlertFixLink link;
        QSharedPointer<XenObject> xenObject = alarm->GetXenObject();
        QSharedPointer<XenObject> target;

        if (QSharedPointer<Host> host = qSharedPointerDynamicCast<Host>(xenObject))
        {
            // The SR is only set when it's AlarmType::Storage
            QSharedPointer<SR> sr;
            if (alarm->GetAlarmType() == AlarmType::Storage)
                sr = resolveAlarmSR(alarm->GetConnection(), alarm->GetSRUuid());
            target = sr ? qSharedPointerCast<XenObject>(sr) : xenObject;
        } else if (QSharedPointer<VM> vm = qSharedPointerDynamicCast<VM>(xenObject))
        {
            QSharedPointer<Host> host = controlDomainZeroHost(vm);
            target = host ? qSharedPointerCast<XenObject>(host) : xenObject;
        }

        if (!target)
            return link;

        link.text = QObject::tr("Alarm Settings");
        link.action = [target]()
        {
            VerticallyTabbedDialog* dialog = nullptr;
            if (QSharedPointer<Host> host = qSharedPointerDynamicCast<Host>(target))
                dialog = new HostPropertiesDialog(host, MainWindow::instance());
            else if (QSharedPointer<VM> vm = qSharedPointerDynamicCast<VM>(target))
                dialog = new VMPropertiesDialog(vm, MainWindow::instance());
            else if (QSharedPointer<SR> sr = qSharedPointerDynamicCast<SR>(target))
                dialog = new StoragePropertiesDialog(sr, MainWindow::instance());

            if (!dialog)
                return;

            dialog->setAttribute(Qt::WA_DeleteOnClose);
            dialog->setModal(true);
            dialog->SelectPerfmonAlertEditPage();
            dialog->exec();
        };
        return link;
    }

    // C# Reference: CertificateAlert.FixLinkAction / FixLinkText
    AlertFixLink getCertificateFixLink(CertificateAlert* alert)
    {
        AlertFixLink link;
        QSharedPointer<Host> host = qSharedPointerDynamicCast<Host>(alert->GetXenObject());
        if (!host)
            return link;

        const QString type = alert->GetMessageType();
        if (type != "HOST_SERVER_CERTIFICATE_EXPIRED" &&
            type != "HOST_SERVER_CERTIFICATE_EXPIRING_07" &&
            type != "HOST_SERVER_CERTIFICATE_EXPIRING_14" &&
            type != "HOST_SERVER_CERTIFICATE_EXPIRING_30")
        {
            return link;
        }

        const QList<QSharedPointer<XenObject>> selection { host };
        InstallCertificateCommand probe(MainWindow::instance());
        probe.SetSelectionOverride(selection);
        if (!probe.CanRun())
            return link;

        link.text = QObject::tr("Install certificate...");
        link.action = [selection]()
        {
            InstallCertificateCommand cmd(MainWindow::instance());
            cmd.SetSelectionOverride(selection);
            if (cmd.CanRun())
                cmd.Run();
        };
        return link;
    }

    // C# Reference: MessageAlert.FixLinkText - Message.FriendlyAction(type) ?? Messages.DETAILS
    QString fixLinkText(const QString& messageType)
    {
        const QString text = Message::FriendlyAction(messageType);
        return text.isEmpty() ? QObject::tr("Details") : text;
    }

    // C# Reference: MessageAlert.FixLinkAction / FixLinkText
    AlertFixLink getMessageFixLink(MessageAlert* alert)
    {
        AlertFixLink link;
        QSharedPointer<XenObject> xenObject = alert->GetXenObject();
        if (!xenObject)
            return link;

        XenConnection* connection = xenObject->GetConnection();
        XenCache* cache = connection ? connection->GetCache() : nullptr;
        if (!cache)
            return link;

        static const QStringList haTypes = {
            "HA_HEARTBEAT_APPROACHING_TIMEOUT",
            "HA_HOST_FAILED",
            "HA_HOST_WAS_FENCED",
            "HA_NETWORK_BONDING_ERROR",
            "HA_POOL_DROP_IN_PLAN_EXISTS_FOR",
            "HA_POOL_OVERCOMMITTED",
            "HA_PROTECTED_VM_RESTART_FAILED",
            "HA_STATEFILE_APPROACHING_TIMEOUT",
            "HA_STATEFILE_LOST",
            "HA_XAPI_HEALTHCHECK_APPROACHING_TIMEOUT",
        };

        const QString type = alert->GetMessageType();
        if (haTypes.contains(type))
        {
            QSharedPointer<Pool> pool = cache->GetPoolOfOne();
            if (!pool)
                return link;

            link.text = fixLinkText(type);
            const QList<QSharedPointer<XenObject>> selection { pool };
            link.action = [selection]()
            {
                HAConfigureCommand cmd(MainWindow::instance());
                cmd.SetSelectionOverride(selection);
                cmd.Run();
            };
        } else if (type == "PBD_PLUG_FAILED_ON_SERVER_START")
        {
            QList<QSharedPointer<XenObject>> selection;
            for (const QSharedPointer<SR>& sr : cache->GetAll<SR>())
                selection.append(sr);

            RepairSRCommand probe(MainWindow::instance());
            probe.SetSelectionOverride(selection);
            if (selection.isEmpty() || !probe.CanRun())
                return link;

            link.text = fixLinkText(type);
            link.action = [selection]()
            {
                RepairSRCommand cmd(MainWindow::instance());
                cmd.SetSelectionOverride(selection);
                if (cmd.CanRun())
                    cmd.Run();
            };
        } else if (type == "MULTIPATH_PERIODIC_ALERT")
        {
            // C# returns Program.ViewLogFiles here (the client's own log folder)
            link.text = fixLinkText(type);
            link.action = []() { MainWindow::ViewLogFiles(MainWindow::instance()); };
        }

        return link;
    }

    AlertFixLink getAlertFixLink(Alert* alert)
    {
        if (!alert)
            return AlertFixLink();

        if (AlarmMessageAlert* alarm = dynamic_cast<AlarmMessageAlert*>(alert))
            return getAlarmFixLink(alarm);
        if (CertificateAlert* certificate = dynamic_cast<CertificateAlert*>(alert))
            return getCertificateFixLink(certificate);
        if (MessageAlert* message = dynamic_cast<MessageAlert*>(alert))
            return getMessageFixLink(message);

        // C# IqnAlert.FixLinkAction: IqnPropertiesCommand, the properties dialog's IQN box
        if (IqnAlert* iqn = qobject_cast<IqnAlert*>(alert))
        {
            QSharedPointer<Host> host = iqn->GetHost();
            if (!host)
                return AlertFixLink();

            AlertFixLink link;
            link.text = iqn->GetFixLinkText();
            link.action = [host]()
            {
                HostPropertiesDialog dialog(host, MainWindow::instance());
                dialog.EditIqn();
                dialog.exec();
            };
            return link;
        }

        return AlertFixLink();
    }
} // namespace

AlertSummaryPage::AlertSummaryPage(QWidget* parent) : NotificationsBasePage(parent), ui(new Ui::AlertSummaryPage), m_dateFilterEnabled(false)
{
    this->ui->setupUi(this);
    this->ui->alertsTable->sortByColumn(4, Qt::DescendingOrder);
    this->ui->alertsTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    this->ui->alertsTable->horizontalHeader()->setSortIndicatorShown(true);
    this->ui->alertsTable->setSortingEnabled(true);
    this->ui->alertsTable->setContextMenuPolicy(Qt::CustomContextMenu);
    
    // Connect table cell clicks for expand/collapse (C# Reference: GridViewAlerts_CellClick)
    connect(this->ui->alertsTable, &QTableWidget::cellClicked, this, &AlertSummaryPage::onExpanderClicked);
    connect(this->ui->alertsTable, &QWidget::customContextMenuRequested, this, &AlertSummaryPage::onAlertsContextMenuRequested);
    
    // Connect to AlertManager signals
    connect(AlertManager::instance(), &AlertManager::collectionChanged, this, &AlertSummaryPage::buildAlertList);
}

AlertSummaryPage::~AlertSummaryPage()
{
    delete this->ui;
}

bool AlertSummaryPage::GetFilterIsOn() const
{
    // C# Reference: AlertSummaryPage.cs FilterAlert() line 283
    return !this->m_severityFilters.isEmpty() || !this->m_serverFilters.isEmpty() || this->m_dateFilterEnabled;
}

void AlertSummaryPage::refreshPage()
{
    this->buildAlertList();
}

void AlertSummaryPage::registerEventHandlers()
{
    // Event handlers already connected in constructor
}

void AlertSummaryPage::deregisterEventHandlers()
{
    // Disconnect handled automatically by Qt on destruction
}

void AlertSummaryPage::buildAlertList()
{
    if (!this->isVisible())
        return;

    const TableClipboardUtils::SortState sortState = TableClipboardUtils::CaptureSortState(this->ui->alertsTable);
    this->ui->alertsTable->setSortingEnabled(false);

    this->ui->alertsTable->setUpdatesEnabled(false);
    this->ui->alertsTable->setRowCount(0);
    
    // Get alerts from AlertManager
    QList<Alert*> alerts = AlertManager::instance()->GetNonDismissingAlerts();
    
    // Apply filters (C# Reference: FilterAlert() line 283)
    QList<Alert*> filteredAlerts;
    for (Alert* alert : alerts)
    {
        if (!this->filterAlert(alert))
            filteredAlerts.append(alert);
    }
    this->updateActionEnablement();
    
    for (Alert* alert : filteredAlerts)
    {
        int row = this->ui->alertsTable->rowCount();
        this->ui->alertsTable->insertRow(row);
        
        // Column 0: Expand/collapse icon (C# Reference: GridViewAlerts_CellClick)
        QTableWidgetItem* expandItem = new QTableWidgetItem();
        expandItem->setIcon(this->getExpanderIcon(alert->GetUUID()));
        expandItem->setData(Qt::UserRole, QVariant::fromValue(alert));
        this->ui->alertsTable->setItem(row, 0, expandItem);
        
        // Column 1: Severity (GetPriority)
        QString severity = Alert::PriorityToString(alert->GetPriority());
        QTableWidgetItem* severityItem = new QTableWidgetItem(severity);
        this->ui->alertsTable->setItem(row, 1, severityItem);
        
        // Column 2: Message (GetTitle + description if expanded)
        QString message = alert->GetTitle();
        bool isExpanded = this->m_expandedAlerts.contains(alert->GetUUID());
        if (isExpanded && !alert->GetDescription().isEmpty() && alert->GetDescription() != alert->GetTitle())
        {
            message += "\n" + alert->GetDescription();
        }
        QTableWidgetItem* messageItem = new QTableWidgetItem(message);
        this->ui->alertsTable->setItem(row, 2, messageItem);
        
        // Column 3: Location (AppliesTo)
        QString location = alert->AppliesTo();
        QTableWidgetItem* locationItem = new QTableWidgetItem(location);
        this->ui->alertsTable->setItem(row, 3, locationItem);
        
        // Column 4: Date
        QString dateStr = alert->GetTimestamp().toString("yyyy-MM-dd HH:mm:ss");
        QTableWidgetItem* dateItem = new QTableWidgetItem(dateStr);
        dateItem->setData(Qt::UserRole, alert->GetTimestamp());
        this->ui->alertsTable->setItem(row, 4, dateItem);
        
        // Column 5: Actions dropdown (C# Reference: GetAlertActionItems())
        QToolButton* actionBtn = new QToolButton();
        actionBtn->setText(tr("Actions"));
        actionBtn->setPopupMode(QToolButton::InstantPopup);
        
        QMenu* actionMenu = new QMenu(actionBtn);

        const AlertFixLink fixLink = getAlertFixLink(alert);
        if (fixLink.IsValid())
        {
            QAction* fixAction = actionMenu->addAction(fixLink.text);
            const std::function<void()> fix = fixLink.action;
            connect(fixAction, &QAction::triggered, this, [fix]() { fix(); });
        }

        if (alert->IsAllowedToDismiss())
        {
            QAction* dismissAction = actionMenu->addAction(tr("Dismiss"));
            connect(dismissAction, &QAction::triggered, this, [this, alert]()
            {
                this->dismissAlerts(QList<Alert*>() << alert,
                                   true,
                                   tr("Dismiss Alert"),
                                   tr("Are you sure you want to dismiss this alert?"));
            });
        }

        if (!actionMenu->isEmpty())
            actionMenu->addSeparator();

        const QString alertUuid = alert->GetUUID();
        QAction* copyAction = actionMenu->addAction(tr("Copy"));
        connect(copyAction, &QAction::triggered, this, [this, alertUuid]()
        {
            const int alertRow = this->rowForAlert(alertUuid);
            if (alertRow >= 0)
                this->copyRowsToClipboard(QList<int>() << alertRow);
        });
        
        actionBtn->setMenu(actionMenu);
        this->ui->alertsTable->setCellWidget(row, 5, actionBtn);
    }

    this->ui->alertsTable->setUpdatesEnabled(true);
    TableClipboardUtils::RestoreSortState(this->ui->alertsTable, sortState, 4, Qt::DescendingOrder);

    // C# _Rebuild: OnFiltersChanged
    this->onFiltersChanged();
}

bool AlertSummaryPage::filterAlert(Alert* alert) const
{
    // C# Reference: AlertSummaryPage.cs FilterAlert() line 283
    // Returns true if alert should be HIDDEN
    
    // Filter by severity
    if (!this->m_severityFilters.isEmpty())
    {
        if (!this->m_severityFilters.contains(alert->GetPriority()))
            return true;  // Hide this alert
    }
    
    // Filter by server (appliesTo location)
    if (!this->m_serverFilters.isEmpty())
    {
        QString location = alert->AppliesTo();
        bool found = false;
        for (const QString& filter : this->m_serverFilters)
        {
            if (location.contains(filter, Qt::CaseInsensitive))
            {
                found = true;
                break;
            }
        }
        if (!found)
            return true;  // Hide this alert
    }
    
    // Filter by date range
    if (this->m_dateFilterEnabled)
    {
        QDateTime timestamp = alert->GetTimestamp();
        if (timestamp < this->m_dateFilterFrom || timestamp > this->m_dateFilterTo)
            return true;  // Hide this alert
    }
    
    return false;  // Show this alert
}

QIcon AlertSummaryPage::getExpanderIcon(const QString& alertUuid) const
{
    // C# Reference: GridViewAlerts expandedState dictionary
    bool isExpanded = this->m_expandedAlerts.contains(alertUuid);
    QString iconPath = isExpanded ? 
        ":/images/expanded_triangle.png" : 
        ":/images/contracted_triangle.png";
    return QIcon(iconPath);
}

// Slots

void AlertSummaryPage::onExpanderClicked(int row, int column)
{
    // C# Reference: GridViewAlerts_CellClick() line 307
    if (column != 0)
        return;  // Only handle clicks on expand column
    
    QTableWidgetItem* item = this->ui->alertsTable->item(row, 0);
    if (!item)
        return;
    
    Alert* alert = item->data(Qt::UserRole).value<Alert*>();
    if (!alert)
        return;
    
    // Toggle expanded state
    QString uuid = alert->GetUUID();
    if (this->m_expandedAlerts.contains(uuid))
        this->m_expandedAlerts.remove(uuid);
    else
        this->m_expandedAlerts.insert(uuid);
    
    // Rebuild list to show/hide description
    this->buildAlertList();
}

void AlertSummaryPage::onAlertsContextMenuRequested(const QPoint& pos)
{
    const QModelIndex index = this->ui->alertsTable->indexAt(pos);
    if (index.isValid() && !this->ui->alertsTable->selectionModel()->isRowSelected(index.row(), QModelIndex()))
    {
        this->ui->alertsTable->clearSelection();
        this->ui->alertsTable->selectRow(index.row());
    }

    const QModelIndexList selectedRowIndexes = this->ui->alertsTable->selectionModel()->selectedRows();
    QList<int> selectedRows;
    selectedRows.reserve(selectedRowIndexes.size());
    for (const QModelIndex& rowIndex : selectedRowIndexes)
        selectedRows.append(rowIndex.row());

    QList<Alert*> alerts = this->selectedAlerts(index.isValid() ? index.row() : -1);

    QMenu menu(this->ui->alertsTable);
    QAction* copyAction = menu.addAction(tr("Copy"));
    QAction* dismissAction = menu.addAction(tr("Dismiss"));
    copyAction->setEnabled(!selectedRows.isEmpty());
    dismissAction->setEnabled(std::any_of(alerts.cbegin(), alerts.cend(), [](const Alert* alert) { return alert->IsAllowedToDismiss(); }));
    if (!alerts.isEmpty() && !dismissAction->isEnabled())
    {
        menu.setToolTipsVisible(true);
        dismissAction->setToolTip(tr("You have no permission to dismiss the selected alerts."));
    }

    QAction* chosen = menu.exec(this->ui->alertsTable->viewport()->mapToGlobal(pos));
    if (!chosen)
        return;

    if (chosen == copyAction)
    {
        this->copyRowsToClipboard(selectedRows);
        return;
    }

    if (chosen == dismissAction)
    {
        const QString text = alerts.size() == 1
                                 ? tr("Are you sure you want to dismiss 1 selected alert?")
                                 : tr("Are you sure you want to dismiss %1 selected alert(s)?").arg(alerts.size());
        this->dismissAlerts(alerts, true, tr("Dismiss Selected Alerts"), text);
    }
}

void AlertSummaryPage::onFilterBySeverity()
{
    // C# Reference: toolStripDropDownSeveritiesFilter similar to EventsPage status filter
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Filter by Severity"));
    
    QVBoxLayout* layout = new QVBoxLayout(&dialog);
    
    // Create checkboxes for each priority level
    QCheckBox* cbPriority1 = new QCheckBox(tr("Priority 1 (Critical)"), &dialog);
    QCheckBox* cbPriority2 = new QCheckBox(tr("Priority 2 (High)"), &dialog);
    QCheckBox* cbPriority3 = new QCheckBox(tr("Priority 3 (Medium)"), &dialog);
    QCheckBox* cbPriority4 = new QCheckBox(tr("Priority 4 (Low)"), &dialog);
    QCheckBox* cbPriority5 = new QCheckBox(tr("Priority 5 (Info)"), &dialog);
    
    // Set current filter state
    cbPriority1->setChecked(this->m_severityFilters.isEmpty() || 
                           this->m_severityFilters.contains(AlertPriority::Priority1));
    cbPriority2->setChecked(this->m_severityFilters.isEmpty() || 
                           this->m_severityFilters.contains(AlertPriority::Priority2));
    cbPriority3->setChecked(this->m_severityFilters.isEmpty() || 
                           this->m_severityFilters.contains(AlertPriority::Priority3));
    cbPriority4->setChecked(this->m_severityFilters.isEmpty() || 
                           this->m_severityFilters.contains(AlertPriority::Priority4));
    cbPriority5->setChecked(this->m_severityFilters.isEmpty() || 
                           this->m_severityFilters.contains(AlertPriority::Priority5));
    
    layout->addWidget(cbPriority1);
    layout->addWidget(cbPriority2);
    layout->addWidget(cbPriority3);
    layout->addWidget(cbPriority4);
    layout->addWidget(cbPriority5);
    
    // Add buttons
    QDialogButtonBox* buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    
    if (dialog.exec() == QDialog::Accepted)
    {
        // Update filter state
        this->m_severityFilters.clear();
        
        if (cbPriority1->isChecked())
            this->m_severityFilters.insert(AlertPriority::Priority1);
        if (cbPriority2->isChecked())
            this->m_severityFilters.insert(AlertPriority::Priority2);
        if (cbPriority3->isChecked())
            this->m_severityFilters.insert(AlertPriority::Priority3);
        if (cbPriority4->isChecked())
            this->m_severityFilters.insert(AlertPriority::Priority4);
        if (cbPriority5->isChecked())
            this->m_severityFilters.insert(AlertPriority::Priority5);
        
        // If all are checked, clear the filter (show all)
        if (cbPriority1->isChecked() && cbPriority2->isChecked() && 
            cbPriority3->isChecked() && cbPriority4->isChecked() && 
            cbPriority5->isChecked())
        {
            this->m_severityFilters.clear();
        }
        
        this->buildAlertList();
    }
}

void AlertSummaryPage::onFilterByServer()
{
    // C# Reference: toolStripDropDownButtonServerFilter similar to EventsPage location filter
    // Get list of all unique locations from alerts
    QSet<QString> allLocations;
    const QList<Alert*> alerts = AlertManager::instance()->GetNonDismissingAlerts();
    
    for (Alert* alert : alerts)
    {
        QString location = alert->AppliesTo();
        if (!location.isEmpty())
            allLocations.insert(location);
    }
    
    if (allLocations.isEmpty())
    {
        QMessageBox::information(this, tr("Filter by Server"),
                               tr("No servers available to filter."));
        return;
    }
    
    // Create dialog with checkboxes for each location
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Filter by Server"));
    
    QVBoxLayout* layout = new QVBoxLayout(&dialog);
    
    QMap<QString, QCheckBox*> locationCheckboxes;
    
    for (const QString& location : allLocations)
    {
        QCheckBox* cb = new QCheckBox(location, &dialog);
        cb->setChecked(this->m_serverFilters.isEmpty() || 
                      this->m_serverFilters.contains(location));
        layout->addWidget(cb);
        locationCheckboxes[location] = cb;
    }
    
    // Add buttons
    QDialogButtonBox* buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    
    if (dialog.exec() == QDialog::Accepted)
    {
        // Update filter state
        this->m_serverFilters.clear();
        
        bool allChecked = true;
        for (auto it = locationCheckboxes.begin(); it != locationCheckboxes.end(); ++it)
        {
            if (it.value()->isChecked())
                this->m_serverFilters.append(it.key());
            else
                allChecked = false;
        }
        
        // If all are checked, clear the filter (show all)
        if (allChecked)
            this->m_serverFilters.clear();
        
        this->buildAlertList();
    }
}

void AlertSummaryPage::onFilterByDate()
{
    // C# Reference: toolStripDropDownButtonDateFilter similar to EventsPage date filter
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Filter by Dates"));
    
    QVBoxLayout* layout = new QVBoxLayout(&dialog);
    
    // Radio buttons for preset date ranges
    QRadioButton* rbShowAll = new QRadioButton(tr("Show All"), &dialog);
    QRadioButton* rbLast24Hours = new QRadioButton(tr("Last 24 Hours"), &dialog);
    QRadioButton* rbLast3Days = new QRadioButton(tr("Last 3 Days"), &dialog);
    QRadioButton* rbLast7Days = new QRadioButton(tr("Last 7 Days"), &dialog);
    QRadioButton* rbLast30Days = new QRadioButton(tr("Last 30 Days"), &dialog);
    QRadioButton* rbCustom = new QRadioButton(tr("Custom Range"), &dialog);
    
    // Date edit widgets for custom range
    QWidget* customWidget = new QWidget(&dialog);
    QHBoxLayout* customLayout = new QHBoxLayout(customWidget);
    QLabel* lblFrom = new QLabel(tr("From:"), customWidget);
    QDateEdit* dateFrom = new QDateEdit(customWidget);
    dateFrom->setCalendarPopup(true);
    dateFrom->setDate(QDate::currentDate().addDays(-7));
    QLabel* lblTo = new QLabel(tr("To:"), customWidget);
    QDateEdit* dateTo = new QDateEdit(customWidget);
    dateTo->setCalendarPopup(true);
    dateTo->setDate(QDate::currentDate());
    customLayout->addWidget(lblFrom);
    customLayout->addWidget(dateFrom);
    customLayout->addWidget(lblTo);
    customLayout->addWidget(dateTo);
    customWidget->setEnabled(false);
    
    // Set current state
    rbShowAll->setChecked(!this->m_dateFilterEnabled);
    
    layout->addWidget(rbShowAll);
    layout->addWidget(rbLast24Hours);
    layout->addWidget(rbLast3Days);
    layout->addWidget(rbLast7Days);
    layout->addWidget(rbLast30Days);
    layout->addWidget(rbCustom);
    layout->addWidget(customWidget);
    
    // Enable custom date fields when custom is selected
    connect(rbCustom, &QRadioButton::toggled, customWidget, &QWidget::setEnabled);
    
    // Add buttons
    QDialogButtonBox* buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    
    if (dialog.exec() == QDialog::Accepted)
    {
        QDateTime now = QDateTime::currentDateTime();
        
        if (rbShowAll->isChecked())
        {
            this->m_dateFilterEnabled = false;
        }
        else if (rbLast24Hours->isChecked())
        {
            this->m_dateFilterEnabled = true;
            this->m_dateFilterFrom = now.addDays(-1);
            this->m_dateFilterTo = now;
        }
        else if (rbLast3Days->isChecked())
        {
            this->m_dateFilterEnabled = true;
            this->m_dateFilterFrom = now.addDays(-3);
            this->m_dateFilterTo = now;
        }
        else if (rbLast7Days->isChecked())
        {
            this->m_dateFilterEnabled = true;
            this->m_dateFilterFrom = now.addDays(-7);
            this->m_dateFilterTo = now;
        }
        else if (rbLast30Days->isChecked())
        {
            this->m_dateFilterEnabled = true;
            this->m_dateFilterFrom = now.addDays(-30);
            this->m_dateFilterTo = now;
        }
        else if (rbCustom->isChecked())
        {
            this->m_dateFilterEnabled = true;
            this->m_dateFilterFrom = QDateTime(dateFrom->date(), QTime(0, 0, 0));
            this->m_dateFilterTo = QDateTime(dateTo->date(), QTime(23, 59, 59));
        }
        
        this->buildAlertList();
    }
}

void AlertSummaryPage::updateActionEnablement()
{
    // C# UpdateActionEnablement
    const QList<Alert*> alerts = AlertManager::instance()->GetNonDismissingAlerts();
    const bool canDismiss = std::any_of(alerts.cbegin(), alerts.cend(), [](const Alert* alert) { return alert->IsAllowedToDismiss(); });
    this->ui->actionDismiss->setEnabled(canDismiss);
    this->ui->actionDismiss->setToolTip(canDismiss ? this->ui->actionDismiss->text()
        : alerts.isEmpty() ? tr("There are no system alerts available to dismiss.")
                           : tr("For every server that currently has system alerts your current role is not privileged enough to dismiss them."));
    this->ui->actionExportAll->setEnabled(!alerts.isEmpty());
}

void AlertSummaryPage::onDismissAll()
{
    // C# Reference: tsbtnDismissAll_Click
    const QList<Alert*> alerts = AlertManager::instance()->GetNonDismissingAlerts();
    
    if (alerts.isEmpty())
        return;

    QList<Alert*> alertsToDismiss = alerts;

    if (this->GetFilterIsOn())
    {
        QMessageBox msgBox(this);
        msgBox.setWindowTitle(tr("Dismiss Alerts"));
        msgBox.setText(tr("Do you want to dismiss all alerts, or only the filtered visible alerts?"));
        msgBox.setIcon(QMessageBox::Question);

        QPushButton* dismissAllBtn = msgBox.addButton(tr("Dismiss All"), QMessageBox::YesRole);
        QPushButton* dismissFilteredBtn = msgBox.addButton(tr("Dismiss Filtered"), QMessageBox::NoRole);
        msgBox.addButton(QMessageBox::Cancel);

        msgBox.exec();

        QAbstractButton* clicked = msgBox.clickedButton();
        if (clicked == dismissAllBtn)
        {
            alertsToDismiss = alerts;
        }
        else if (clicked == dismissFilteredBtn)
        {
            alertsToDismiss.clear();
            QSet<QString> seen;
            for (int row = 0; row < this->ui->alertsTable->rowCount(); ++row)
            {
                QTableWidgetItem* item = this->ui->alertsTable->item(row, 0);
                if (!item)
                    continue;

                Alert* alert = item->data(Qt::UserRole).value<Alert*>();
                if (!alert)
                    continue;

                const QString uuid = alert->GetUUID();
                if (seen.contains(uuid))
                    continue;

                seen.insert(uuid);
                alertsToDismiss.append(alert);
            }
        }
        else
        {
            return;
        }

        this->dismissAlerts(alertsToDismiss, false, QString(), QString());
        return;
    }

    this->dismissAlerts(alertsToDismiss,
                        true,
                        tr("Dismiss All Alerts"),
                        tr("Are you sure you want to dismiss all %1 alerts?").arg(alertsToDismiss.count()));
}

void AlertSummaryPage::onDismissSelected()
{
    QList<Alert*> alertsToDismiss = this->selectedAlerts();
    if (alertsToDismiss.isEmpty())
        return;

    this->dismissAlerts(alertsToDismiss,
                        true,
                        tr("Dismiss Selected Alerts"),
                        tr("Are you sure you want to dismiss %1 selected alert(s)?").arg(alertsToDismiss.size()));
}

QList<Alert*> AlertSummaryPage::selectedAlerts(int fallbackRow) const
{
    QList<Alert*> alerts;
    QSet<QString> seen;

    auto appendFromRow = [&](int row)
    {
        if (row < 0 || row >= this->ui->alertsTable->rowCount())
            return;

        QTableWidgetItem* item = this->ui->alertsTable->item(row, 0);
        if (!item)
            return;

        Alert* alert = item->data(Qt::UserRole).value<Alert*>();
        if (!alert)
            return;

        if (seen.contains(alert->GetUUID()))
            return;

        seen.insert(alert->GetUUID());
        alerts.append(alert);
    };

    const QModelIndexList selectedRows = this->ui->alertsTable->selectionModel()->selectedRows();
    for (const QModelIndex& index : selectedRows)
        appendFromRow(index.row());

    if (alerts.isEmpty() && fallbackRow >= 0)
        appendFromRow(fallbackRow);

    return alerts;
}

void AlertSummaryPage::dismissAlerts(const QList<Alert*>& alerts, bool confirm, const QString& title, const QString& text)
{
    if (alerts.isEmpty())
        return;

    if (confirm && !SettingsManager::instance().GetDoNotConfirmDismissAlerts())
    {
        QMessageBox::StandardButton reply = QMessageBox::question(
            this,
            title,
            text,
            QMessageBox::Yes | QMessageBox::No
        );

        if (reply != QMessageBox::Yes)
            return;
    }

    // C# Reference: AlertSummaryPage.DismissAlerts() - group by connection and run a
    // DismissAlertsAction per connection, hiding the alerts while it runs
    QHash<XenConnection*, QStringList> messageRefsByConnection;
    QList<Alert*> localAlerts;

    for (Alert* alert : alerts)
    {
        if (!alert || !alert->IsAllowedToDismiss())
            continue;

        MessageAlert* messageAlert = dynamic_cast<MessageAlert*>(alert);
        if (messageAlert && messageAlert->GetConnection() && !messageAlert->GetOpaqueRef().isEmpty())
        {
            messageAlert->SetDismissing(true);
            messageRefsByConnection[messageAlert->GetConnection()].append(messageAlert->GetOpaqueRef());
        } else
        {
            localAlerts.append(alert);
        }
    }

    // Alerts without a server-side message are only removed from the client
    for (Alert* alert : localAlerts)
    {
        alert->Dismiss();
        AlertManager::instance()->RemoveAlert(alert);
    }

    // Alerts are looked up again by message ref when the action finishes, because
    // AlertManager may have deleted them in the meantime (e.g. on a message "del" event)
    auto matchesMessage = [](Alert* alert, XenConnection* connection, const QSet<QString>& refs)
    {
        MessageAlert* messageAlert = dynamic_cast<MessageAlert*>(alert);
        return messageAlert && messageAlert->GetConnection() == connection && refs.contains(messageAlert->GetOpaqueRef());
    };

    for (auto it = messageRefsByConnection.cbegin(); it != messageRefsByConnection.cend(); ++it)
    {
        XenConnection* connection = it.key();
        const QStringList& refList = it.value();
        const QSet<QString> refs(refList.cbegin(), refList.cend());

        DismissAlertsAction* action = new DismissAlertsAction(connection, refList);

        connect(action, &AsyncOperation::completed, this, [connection, refs, matchesMessage]()
        {
            AlertManager::instance()->RemoveAlerts([&](Alert* alert) { return matchesMessage(alert, connection, refs); });
        });

        auto restoreAlerts = [connection, refs, matchesMessage]()
        {
            for (Alert* alert : AlertManager::instance()->GetAllAlerts())
            {
                if (matchesMessage(alert, connection, refs))
                    alert->SetDismissing(false);
            }
            // Rebuilds this list and updates the unread count
            AlertManager::instance()->NotifyCollectionChanged();
        };
        connect(action, &AsyncOperation::failed, this, restoreAlerts);
        connect(action, &AsyncOperation::cancelled, this, restoreAlerts);

        action->RunAsync(true);
    }

    // Alerts marked as dismissing drop out of the list and the unread count
    if (!messageRefsByConnection.isEmpty())
        AlertManager::instance()->NotifyCollectionChanged();
}

int AlertSummaryPage::rowForAlert(const QString& alertUuid) const
{
    for (int row = 0; row < this->ui->alertsTable->rowCount(); ++row)
    {
        QTableWidgetItem* item = this->ui->alertsTable->item(row, 0);
        Alert* alert = item ? item->data(Qt::UserRole).value<Alert*>() : nullptr;
        if (alert && alert->GetUUID() == alertUuid)
            return row;
    }
    return -1;
}

void AlertSummaryPage::copyRowsToClipboard(const QList<int>& rows) const
{
    if (rows.isEmpty())
        return;

    QList<int> sortedRows = rows;
    std::sort(sortedRows.begin(), sortedRows.end());

    QStringList lines;
    for (int row : sortedRows)
    {
        QStringList cells;
        // Severity, Message, Location, Date (skip expander + actions columns)
        for (int col = 1; col <= 4; ++col)
        {
            QTableWidgetItem* item = this->ui->alertsTable->item(row, col);
            cells.append(item ? item->text() : QString());
        }
        lines.append(cells.join('\t'));
    }

    QApplication::clipboard()->setText(lines.join('\n'));
}
