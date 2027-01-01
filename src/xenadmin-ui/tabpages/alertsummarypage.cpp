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
#include <QDialog>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QSaveFile>
#include <QActionGroup>
#include <QDateEdit>
#include <QDialogButtonBox>
#include <QMessageBox>
#include <QClipboard>
#include <QApplication>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <algorithm>
#include <functional>
#include <stdexcept>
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
#include "xenlib/xen/actions/delegatedasyncoperation.h"
#include "xenlib/xen/network/connection.h"
#include "xenlib/xen/network/connectionsmanager.h"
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

AlertSummaryPage::AlertSummaryPage(QWidget* parent) : NotificationsBasePage(parent), ui(new Ui::AlertSummaryPage)
{
    this->ui->setupUi(this);
    this->ui->alertsTable->sortByColumn(4, Qt::DescendingOrder);
    this->ui->alertsTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    this->ui->alertsTable->horizontalHeader()->setSortIndicatorShown(true);
    this->ui->alertsTable->setSortingEnabled(true);
    this->ui->alertsTable->setContextMenuPolicy(Qt::CustomContextMenu);
    
    // The messages wrap at the width of their column
    connect(this->ui->alertsTable->horizontalHeader(), &QHeaderView::sectionResized, this, [this](int column)
    {
        if (column == 2)
            this->ui->alertsTable->resizeRowsToContents();
    });

    // Connect table cell clicks for expand/collapse (C# Reference: GridViewAlerts_CellClick)
    connect(this->ui->alertsTable, &QTableWidget::cellClicked, this, &AlertSummaryPage::onExpanderClicked);
    connect(this->ui->alertsTable, &QWidget::customContextMenuRequested, this, &AlertSummaryPage::onAlertsContextMenuRequested);
    
    connect(this->ui->alertsTable, &QTableWidget::itemSelectionChanged, this, &AlertSummaryPage::updateActionEnablement);

    this->setupSeverityFilter();
    QMenu* serverMenu = this->addFilterMenu(this->ui->actionFilterServer);
    connect(serverMenu, &QMenu::aboutToShow, this, [this, serverMenu]() { this->fillServerFilter(serverMenu); });
    this->setupDateFilter();
    connect(this->ui->actionRefresh, &QAction::triggered, this, &AlertSummaryPage::buildAlertList);
    connect(this->ui->actionExportAll, &QAction::triggered, this, &AlertSummaryPage::onExportAll);
    connect(this->ui->actionDismiss, &QAction::triggered, this, &AlertSummaryPage::onDismissAll);
    connect(this->ui->actionDismissSelected, &QAction::triggered, this, &AlertSummaryPage::onDismissSelected);

    // Connect to AlertManager signals
    // Each change builds the whole list again, and many can come at once
    this->m_rebuildTimer->setSingleShot(true);
    this->m_rebuildTimer->setInterval(250);
    connect(this->m_rebuildTimer, &QTimer::timeout, this, &AlertSummaryPage::buildAlertList);
    connect(AlertManager::instance(), &AlertManager::collectionChanged, this, [this]()
    {
        if (!this->m_rebuildTimer->isActive())
            this->m_rebuildTimer->start();
    });
}

AlertSummaryPage::~AlertSummaryPage()
{
    delete this->ui;
}

bool AlertSummaryPage::GetFilterIsOn() const
{
    // C# Reference: AlertSummaryPage.cs FilterAlert() line 283
    return !this->m_hiddenSeverities.isEmpty() || !this->m_hiddenHosts.isEmpty()
        || this->m_dateFilterFrom.isValid() || this->m_dateFilterTo.isValid();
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
    this->m_rebuildTimer->stop();
    if (!this->isVisible())
        return;

    const TableClipboardUtils::SortState sortState = TableClipboardUtils::CaptureSortState(this->ui->alertsTable);
    this->ui->alertsTable->setSortingEnabled(false);

    const QStringList selected = this->selectedAlerts();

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
    
    this->ui->alertsTable->setRowCount(filteredAlerts.size());
    for (int row = 0; row < filteredAlerts.size(); ++row)
    {
        Alert* alert = filteredAlerts.at(row);

        // Column 0: Expand/collapse icon (C# Reference: GridViewAlerts_CellClick)
        QTableWidgetItem* expandItem = new QTableWidgetItem();
        expandItem->setIcon(this->getExpanderIcon(alert->GetUUID()));
        expandItem->setData(Qt::UserRole, alert->GetUUID());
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

        const QString alertUuid = alert->GetUUID();
        if (alert->IsAllowedToDismiss())
        {
            QAction* dismissAction = actionMenu->addAction(tr("Dismiss"));
            connect(dismissAction, &QAction::triggered, this, [this, alertUuid]()
            {
                this->dismissAlerts(QStringList() << alertUuid,
                                   true,
                                   tr("Dismiss Alert"),
                                   tr("Are you sure you want to dismiss this alert?"));
            });
        }

        if (!actionMenu->isEmpty())
            actionMenu->addSeparator();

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
    this->ui->alertsTable->resizeRowsToContents(); // Expanded alerts show their description

    if (!selected.isEmpty())
    {
        const QSet<QString> selectedUuids(selected.cbegin(), selected.cend());
        QItemSelection selection;
        const QAbstractItemModel* model = this->ui->alertsTable->model();
        for (int row = 0; row < this->ui->alertsTable->rowCount(); ++row)
        {
            if (selectedUuids.contains(this->uuidOfRow(row)))
                selection.select(model->index(row, 0), model->index(row, 0));
        }
        this->ui->alertsTable->selectionModel()->select(selection, QItemSelectionModel::Select | QItemSelectionModel::Rows);
    }
    this->updateActionEnablement();

    // C# _Rebuild: OnFiltersChanged
    this->onFiltersChanged();
}

bool AlertSummaryPage::filterAlert(Alert* alert) const
{
    // C# Reference: AlertSummaryPage.cs FilterAlert() line 283
    // Returns true if alert should be HIDDEN
    
    if (this->m_hiddenSeverities.contains(alert->GetPriority()))
        return true;

    // Alerts that don't belong to a server are always shown
    if (this->m_hiddenHosts.contains(alert->GetHostUuid()))
        return true;

    const QDateTime timestamp = alert->GetTimestamp();
    return (this->m_dateFilterFrom.isValid() && timestamp < this->m_dateFilterFrom)
        || (this->m_dateFilterTo.isValid() && timestamp > this->m_dateFilterTo);
}

QIcon AlertSummaryPage::getExpanderIcon(const QString& alertUuid) const
{
    // C# Reference: GridViewAlerts expandedState dictionary
    bool isExpanded = this->m_expandedAlerts.contains(alertUuid);
    QString iconPath = isExpanded ? 
        ":/icons/expanded_triangle.png" : 
        ":/icons/contracted_triangle.png";
    return QIcon(iconPath);
}

// Slots

void AlertSummaryPage::onExpanderClicked(int row, int column)
{
    // C# Reference: GridViewAlerts_CellClick() line 307
    if (column != 0)
        return;  // Only handle clicks on expand column
    
    const QString uuid = this->uuidOfRow(row);
    if (uuid.isEmpty())
        return;

    // Toggle expanded state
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

    const QStringList alerts = this->selectedAlerts(index.isValid() ? index.row() : -1);

    QMenu menu(this->ui->alertsTable);
    QAction* copyAction = menu.addAction(tr("Copy"));
    QAction* dismissAction = menu.addAction(tr("Dismiss"));
    copyAction->setEnabled(!selectedRows.isEmpty());
    dismissAction->setEnabled(canDismissAny(findAlerts(alerts)));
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

QMenu* AlertSummaryPage::addFilterMenu(QAction* action)
{
    QMenu* menu = new QMenu(this);
    menu->setToolTipsVisible(true);
    action->setMenu(menu);
    // By default only the small arrow opens the menu
    if (QToolButton* button = qobject_cast<QToolButton*>(this->ui->toolBar->widgetForAction(action)))
        button->setPopupMode(QToolButton::InstantPopup);
    return menu;
}

void AlertSummaryPage::setupSeverityFilter()
{
    // C# Reference: FilterSeveritiesToolStripDropDownButton
    struct Severity
    {
        AlertPriority priority;
        QString text;
        QString detail;
    };
    const QList<Severity> severities = {
        {AlertPriority::Priority1, tr("&Critical"), tr("Data loss imminent")},
        {AlertPriority::Priority2, tr("&Major"), tr("Service loss imminent")},
        {AlertPriority::Priority3, tr("&Warning"), tr("Service degraded")},
        {AlertPriority::Priority4, tr("Mi&nor"), tr("Service recovered")},
        {AlertPriority::Priority5, tr("&Information"), tr("Informational")},
        {AlertPriority::Unknown, tr("&Unknown"), tr("Unknown severity")},
    };

    QMenu* menu = this->addFilterMenu(this->ui->actionFilterSeverity);
    QList<QAction*> actions;
    for (const Severity& severity : severities)
    {
        // The list shows the number
        const QString number = severity.priority == AlertPriority::Unknown ? QString()
            : QString(" (%1)").arg(Alert::PriorityToString(severity.priority));
        QAction* action = menu->addAction(severity.text + number);
        action->setToolTip(severity.detail);
        action->setCheckable(true);
        action->setChecked(true);
        actions.append(action);
        const AlertPriority priority = severity.priority;
        connect(action, &QAction::triggered, this, [this, priority](bool shown)
        {
            if (shown)
                this->m_hiddenSeverities.remove(priority);
            else
                this->m_hiddenSeverities.insert(priority);
            this->buildAlertList();
        });
    }

    menu->addSeparator();
    QAction* showAll = menu->addAction(tr("Show &All"));
    connect(menu, &QMenu::aboutToShow, this, [this, showAll]() { showAll->setEnabled(!this->m_hiddenSeverities.isEmpty()); });
    connect(showAll, &QAction::triggered, this, [this, actions]()
    {
        for (QAction* action : actions)
            action->setChecked(true);
        this->m_hiddenSeverities.clear();
        this->buildAlertList();
    });
}

void AlertSummaryPage::fillServerFilter(QMenu* menu)
{
    // C# Reference: FilterLocationToolStripDropDownButton. A menu entry can't both be ticked and
    // open a submenu here, so the servers of a pool are listed below it.
    menu->clear();

    const auto addEntry = [this, menu](const QString& text, const QStringList& hosts)
    {
        // An ampersand in a name isn't a shortcut
        QAction* action = menu->addAction(QString(text).replace('&', "&&"));
        action->setCheckable(true);
        action->setChecked(std::none_of(hosts.cbegin(), hosts.cend(), [this](const QString& host) { return this->m_hiddenHosts.contains(host); }));
        connect(action, &QAction::triggered, this, [this, hosts](bool shown)
        {
            for (const QString& host : hosts)
            {
                if (shown)
                    this->m_hiddenHosts.remove(host);
                else
                    this->m_hiddenHosts.insert(host);
            }
            this->buildAlertList();
        });
    };

    const QList<XenConnection*> connections = Xen::ConnectionsManager::instance()->GetConnectedConnections();
    for (XenConnection* connection : connections)
    {
        XenCache* cache = connection ? connection->GetCache() : nullptr;
        if (!cache)
            continue;

        QList<QSharedPointer<Host>> hosts = cache->GetAll<Host>();
        std::sort(hosts.begin(), hosts.end(), [](const QSharedPointer<Host>& a, const QSharedPointer<Host>& b)
        {
            return QString::localeAwareCompare(a->GetName(), b->GetName()) < 0;
        });

        const QSharedPointer<Pool> pool = cache->GetPool();
        if (pool && !hosts.isEmpty())
        {
            QStringList uuids;
            for (const QSharedPointer<Host>& host : hosts)
                uuids.append(host->GetUUID());
            addEntry(pool->GetName(), uuids);
        }
        for (const QSharedPointer<Host>& host : hosts)
            addEntry(pool ? "    " + host->GetName() : host->GetName(), QStringList(host->GetUUID()));
    }

    if (menu->isEmpty())
        menu->addAction(tr("No connected servers"))->setEnabled(false);

    menu->addSeparator();
    QAction* showAll = menu->addAction(tr("Show &All"));
    showAll->setEnabled(!this->m_hiddenHosts.isEmpty());
    connect(showAll, &QAction::triggered, this, [this]()
    {
        this->m_hiddenHosts.clear();
        this->buildAlertList();
    });
}

void AlertSummaryPage::setupDateFilter()
{
    // C# Reference: FilterDatesToolStripDropDownButton. The last days have no end, or alerts that
    // arrive later would be hidden.
    QMenu* menu = this->addFilterMenu(this->ui->actionFilterDates);
    QActionGroup* group = new QActionGroup(this);

    const auto addEntry = [this, menu, group](const QString& text, const std::function<QDateTime()>& from)
    {
        QAction* action = group->addAction(menu->addAction(text));
        action->setCheckable(true);
        connect(action, &QAction::triggered, this, [this, from]()
        {
            this->m_dateFilterFrom = from();
            this->m_dateFilterTo = QDateTime();
            this->buildAlertList();
        });
        return action;
    };

    addEntry(tr("Last &24 Hours"), []() { return QDateTime::currentDateTime().addDays(-1); });
    addEntry(tr("Last &3 Days"), []() { return QDate::currentDate().addDays(-3).startOfDay(); });
    addEntry(tr("Last &7 Days"), []() { return QDate::currentDate().addDays(-7).startOfDay(); });
    addEntry(tr("Last 3&0 Days"), []() { return QDate::currentDate().addDays(-30).startOfDay(); });

    QAction* custom = group->addAction(menu->addAction(tr("&Custom...")));
    custom->setCheckable(true);

    menu->addSeparator();
    QAction* showAll = addEntry(tr("Show &All"), []() { return QDateTime(); });
    showAll->setChecked(true);

    // The tick is already on the new entry when it is triggered; back to the old one on Cancel
    this->m_dateFilterAction = showAll;
    connect(group, &QActionGroup::triggered, this, [this, custom](QAction* action)
    {
        if (action == custom && !this->askForDates())
        {
            this->m_dateFilterAction->setChecked(true);
            return;
        }
        this->m_dateFilterAction = action;
    });
}

bool AlertSummaryPage::askForDates()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Filter by Dates"));

    const QDate today = QDate::currentDate();
    QDateEdit* from = new QDateEdit(this->m_dateFilterFrom.isValid() ? this->m_dateFilterFrom.date() : today.addDays(-7), &dialog);
    from->setCalendarPopup(true);
    QDateEdit* to = new QDateEdit(this->m_dateFilterTo.isValid() ? this->m_dateFilterTo.date() : today, &dialog);
    to->setCalendarPopup(true);

    QFormLayout* layout = new QFormLayout(&dialog);
    layout->addRow(tr("&From:"), from);
    layout->addRow(tr("&To:"), to);
    QDialogButtonBox* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addRow(buttons);

    const auto validate = [from, to, buttons]() { buttons->button(QDialogButtonBox::Ok)->setEnabled(from->date() <= to->date()); };
    connect(from, &QDateEdit::dateChanged, &dialog, validate);
    connect(to, &QDateEdit::dateChanged, &dialog, validate);

    if (dialog.exec() != QDialog::Accepted)
        return false;

    this->m_dateFilterFrom = from->date().startOfDay();
    this->m_dateFilterTo = to->date().endOfDay();
    this->buildAlertList();
    return true;
}

bool AlertSummaryPage::canDismissAny(const QList<Alert*>& alerts)
{
    return std::any_of(alerts.cbegin(), alerts.cend(), [](const Alert* alert) { return alert->IsAllowedToDismiss(); });
}

void AlertSummaryPage::updateActionEnablement()
{
    // C# UpdateActionEnablement
    const QList<Alert*> alerts = AlertManager::instance()->GetNonDismissingAlerts();
    const bool canDismiss = canDismissAny(alerts);
    this->ui->actionDismiss->setEnabled(canDismiss);
    this->ui->actionDismiss->setToolTip(canDismiss ? this->ui->actionDismiss->text()
        : alerts.isEmpty() ? tr("There are no system alerts available to dismiss.")
                           : tr("For every server that currently has system alerts your current role is not privileged enough to dismiss them."));
    this->ui->actionExportAll->setEnabled(!alerts.isEmpty());

    const QStringList selected = this->selectedAlerts();
    const bool canDismissSelected = canDismissAny(findAlerts(selected));
    this->ui->actionDismissSelected->setEnabled(canDismissSelected);
    this->ui->actionDismissSelected->setToolTip(canDismissSelected || selected.isEmpty() ? this->ui->actionDismissSelected->text()
        : tr("You have no permission to dismiss the selected alerts."));
}

void AlertSummaryPage::onExportAll()
{
    // C# Reference: toolStripButtonExportAll_Click
    bool exportAll = true;
    if (this->GetFilterIsOn())
    {
        QMessageBox question(QMessageBox::Question, tr("Export All"),
                             tr("You have applied filters to the list of alerts. Do you want to export all alerts from every connected server, "
                                "or only the alerts you have chosen to view?"), QMessageBox::Cancel, this);
        QPushButton* allButton = question.addButton(tr("Export &all"), QMessageBox::YesRole);
        QPushButton* visibleButton = question.addButton(tr("Only export &visible"), QMessageBox::NoRole);
        question.exec();
        if (question.clickedButton() != allButton && question.clickedButton() != visibleButton)
            return;
        exportAll = question.clickedButton() == allButton;
    }

    QString fileName = QFileDialog::getSaveFileName(this, tr("Export All"), QString(),
                                                    tr("Comma Separated Value (*.csv)") + ";;" + tr("All Files (*)"));
    if (fileName.isEmpty())
        return;

    const auto line = [](QStringList cells)
    {
        for (QString& cell : cells)
            cell = '"' + cell.replace('"', "\"\"") + '"';
        return cells.join(',') + '\n';
    };

    // Collected here, because the alerts belong to this thread
    QString text = line({tr("Title"), tr("Severity"), tr("Description"), tr("Applies To"), tr("TimeStamp")});
    const QList<Alert*> alerts = exportAll ? AlertManager::instance()->GetNonDismissingAlerts() : findAlerts(this->visibleAlerts());
    for (const Alert* alert : alerts)
    {
        text += line({alert->GetTitle(), Alert::PriorityToString(alert->GetPriority()), alert->GetDescription(), alert->AppliesTo(),
                      alert->GetTimestamp().toString("yyyy-MM-dd HH:mm:ss")});
    }

    const QString nativeName = QDir::toNativeSeparators(fileName);
    auto* action = new DelegatedAsyncOperation(tr("Export system alerts to %1").arg(nativeName), tr("Exporting system alerts to %1...").arg(nativeName),
                                               [fileName, nativeName, text](DelegatedAsyncOperation* self)
    {
        QSaveFile file(fileName);
        // The byte order mark tells spreadsheet programs that this is UTF-8
        if (!file.open(QIODevice::WriteOnly) || file.write("\xEF\xBB\xBF" + text.toUtf8()) < 0 || !file.commit())
            throw std::runtime_error(tr("Could not write to %1: %2").arg(nativeName, file.errorString()).toStdString());
        self->SetDescription(tr("Exported system alerts to %1").arg(nativeName));
    });
    // Otherwise the failure would only be seen on the Events page
    connect(action, &AsyncOperation::failed, this, [this](const QString& error) { QMessageBox::critical(this, tr("Export All"), error); });
    action->RunAsync(true);
}

void AlertSummaryPage::onDismissAll()
{
    // C# Reference: tsmiDismissAll_Click
    QStringList alerts;
    for (const Alert* alert : AlertManager::instance()->GetNonDismissingAlerts())
        alerts.append(alert->GetUUID());
    if (alerts.isEmpty())
        return;

    if (!this->GetFilterIsOn())
    {
        this->dismissAlerts(alerts, true, tr("Dismiss All Alerts"),
                            tr("This operation will remove permanently all alerts from every connected server. Do you want to continue?"));
        return;
    }

    QMessageBox question(QMessageBox::Question, tr("Dismiss Alerts"),
                         tr("You have applied filters to the list of alerts. Do you want to dismiss all alerts from every connected server, "
                            "or only the alerts you have chosen to view?\n\n"
                            "In both cases the dismissed alerts will be removed from the servers permanently."), QMessageBox::Cancel, this);
    QPushButton* allButton = question.addButton(tr("Dismiss &all"), QMessageBox::YesRole);
    QPushButton* visibleButton = question.addButton(tr("Only dismiss &visible"), QMessageBox::NoRole);
    const QStringList visible = this->visibleAlerts();
    question.exec();
    if (question.clickedButton() == allButton)
        this->dismissAlerts(alerts, false, QString(), QString());
    else if (question.clickedButton() == visibleButton)
        this->dismissAlerts(visible, false, QString(), QString());
}

void AlertSummaryPage::onDismissSelected()
{
    this->dismissAlerts(this->selectedAlerts(), true, tr("Dismiss Selected Alerts"),
                        tr("This operation will remove the selected alerts from the servers permanently. Do you want to continue?"));
}

QString AlertSummaryPage::uuidOfRow(int row) const
{
    const QTableWidgetItem* item = this->ui->alertsTable->item(row, 0);
    return item ? item->data(Qt::UserRole).toString() : QString();
}

QStringList AlertSummaryPage::visibleAlerts() const
{
    QStringList uuids;
    for (int row = 0; row < this->ui->alertsTable->rowCount(); ++row)
        uuids.append(this->uuidOfRow(row));
    return uuids;
}

QStringList AlertSummaryPage::selectedAlerts(int fallbackRow) const
{
    QStringList uuids;
    const QModelIndexList selectedRows = this->ui->alertsTable->selectionModel()->selectedRows();
    for (const QModelIndex& index : selectedRows)
        uuids.append(this->uuidOfRow(index.row()));

    if (uuids.isEmpty() && fallbackRow >= 0)
        uuids.append(this->uuidOfRow(fallbackRow));

    uuids.removeAll(QString());
    return uuids;
}

QList<Alert*> AlertSummaryPage::findAlerts(const QStringList& uuids)
{
    QList<Alert*> found;
    if (uuids.isEmpty())
        return found;

    QHash<QString, Alert*> alerts;
    for (Alert* alert : AlertManager::instance()->GetNonDismissingAlerts())
        alerts.insert(alert->GetUUID(), alert);
    for (const QString& uuid : uuids)
    {
        if (Alert* alert = alerts.value(uuid))
            found.append(alert);
    }
    return found;
}

void AlertSummaryPage::dismissAlerts(const QStringList& uuids, bool confirm, const QString& title, const QString& text)
{
    if (uuids.isEmpty())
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

    // Some may have gone while the question was open
    const QList<Alert*> alerts = findAlerts(uuids);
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
    AlertManager::instance()->NotifyCollectionChanged();
    this->buildAlertList();
}

int AlertSummaryPage::rowForAlert(const QString& alertUuid) const
{
    for (int row = 0; row < this->ui->alertsTable->rowCount(); ++row)
    {
        if (this->uuidOfRow(row) == alertUuid)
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
