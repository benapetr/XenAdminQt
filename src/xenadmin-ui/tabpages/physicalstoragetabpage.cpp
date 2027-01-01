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

#include <QTableWidgetItem>
#include <QMenu>
#include <QDebug>
#include <QMessageBox>
#include <algorithm>
#include <QSet>
#include <QItemSelectionModel>
#include "physicalstoragetabpage.h"
#include "dialogs/actionprogressdialog.h"
#include "ui_physicalstoragetabpage.h"
#include "xenlib/xencache.h"
#include "xenlib/xen/host.h"
#include "xenlib/xen/pbd.h"
#include "xenlib/xen/sr.h"
#include "xenlib/xen/vdi.h"
#include "xenlib/xen/actions/sr/srtrimaction.h"
#include "xenlib/xensearch/common.h"
#include "xenlib/utils/misc.h"
#include "../iconmanager.h"
#include "../mainwindow.h"
#include "../commands/storage/newsrcommand.h"
#include "../commands/storage/trimsrcommand.h"
#include "../commands/storage/detachsrcommand.h"
#include "../commands/storage/storagepropertiescommand.h"
#include "../settingsmanager.h"
#include "../widgets/sizetableitem.h"
#include "../widgets/tableclipboardutils.h"
#include "../widgets/usagebardelegate.h"
#include "xenlib/operations/parallelaction.h"

PhysicalStorageTabPage::PhysicalStorageTabPage(QWidget* parent) : BaseTabPage(parent), ui(new Ui::PhysicalStorageTabPage)
{
    this->ui->setupUi(this);
    this->ui->storageTable->horizontalHeader()->setStretchLastSection(true);
    this->ui->storageTable->horizontalHeader()->setSortIndicatorShown(true);
    this->ui->storageTable->setSortingEnabled(true);
    this->ui->storageTable->setIconSize(QSize(16, 16));
    this->ui->storageTable->setColumnWidth(0, 24);
    this->ui->storageTable->setItemDelegateForColumn(5, new UsageBarDelegate(this->ui->storageTable));

    // Make table read-only (C# PhysicalStoragePage has ReadOnly = true)
    this->ui->storageTable->setEditTriggers(QAbstractItemView::NoEditTriggers);

    // Connect button signals
    connect(this->ui->newSRButton, &QPushButton::clicked, this, &PhysicalStorageTabPage::onNewSRButtonClicked);
    connect(this->ui->trimButton, &QPushButton::clicked, this, &PhysicalStorageTabPage::onTrimButtonClicked);
    connect(this->ui->propertiesButton, &QPushButton::clicked, this, &PhysicalStorageTabPage::onPropertiesButtonClicked);

    // Connect table signals
    connect(this->ui->storageTable, &QTableWidget::customContextMenuRequested, this, &PhysicalStorageTabPage::onStorageTableCustomContextMenuRequested);
    connect(this->ui->storageTable, &QTableWidget::itemSelectionChanged, this, &PhysicalStorageTabPage::onStorageTableSelectionChanged);
    connect(this->ui->storageTable, &QTableWidget::doubleClicked, this, &PhysicalStorageTabPage::onStorageTableDoubleClicked);

    // Update button states
    this->updateButtonStates();

    // The pool because of its default storage
    this->refreshOnChangesOf({XenObjectType::PBD, XenObjectType::SR, XenObjectType::Pool});
}

PhysicalStorageTabPage::~PhysicalStorageTabPage()
{
    delete this->ui;
}

bool PhysicalStorageTabPage::IsApplicableForObjectType(XenObjectType objectType) const
{
    // Physical Storage tab is applicable to Hosts and Pools
    // C# Reference: xenadmin/XenAdmin/MainWindow.cs line 1337
    //   if (!multi && !SearchMode && ((isHostSelected && isHostLive) || isPoolSelected))
    //       newTabs.Add(TabPagePhysicalStorage);
    return objectType == XenObjectType::Host || objectType == XenObjectType::Pool;
}

void PhysicalStorageTabPage::removeObject()
{
    // Another server may have the same storage, which shouldn't be selected then
    this->ui->storageTable->setRowCount(0);
}

void PhysicalStorageTabPage::refreshContent()
{
    const TableClipboardUtils::SortState sortState = TableClipboardUtils::CaptureSortState(this->ui->storageTable);
    this->ui->storageTable->setSortingEnabled(false);

    // Clear table
    this->ui->storageTable->setRowCount(0);

    if (!this->m_object)
    {
        TableClipboardUtils::RestoreSortState(this->ui->storageTable, sortState, 1, Qt::AscendingOrder);
        this->updateButtonStates();
        return;
    }

    this->populateStorage();

    TableClipboardUtils::RestoreSortState(this->ui->storageTable, sortState, 1, Qt::AscendingOrder);

    // Update button states after populating table
    this->updateButtonStates();
}

QList<QSharedPointer<SR>> PhysicalStorageTabPage::shownSRs() const
{
    // C# Reference: PhysicalStoragePage.BuildList() lines 218-279
    QList<QSharedPointer<SR>> srs;
    if (this->m_object->GetObjectType() == XenObjectType::Pool)
    {
        srs = this->m_object->GetCache()->GetAll<SR>();
    } else if (QSharedPointer<Host> host = qSharedPointerDynamicCast<Host>(this->m_object))
    {
        QSet<QString> refs;
        for (const QSharedPointer<PBD>& pbd : host->GetPBDs())
        {
            const QSharedPointer<SR> sr = pbd ? pbd->GetSR() : QSharedPointer<SR>();
            if (!sr || refs.contains(sr->OpaqueRef()))
                continue;
            refs.insert(sr->OpaqueRef());
            srs.append(sr);
        }
    }

    const bool showHidden = SettingsManager::instance().GetShowHiddenObjects();
    srs.erase(std::remove_if(srs.begin(), srs.end(), [showHidden](const QSharedPointer<SR>& sr)
    {
        return !sr || !sr->IsValid() || sr->IsToolsSR() || !sr->Show(showHidden);
    }), srs.end());
    std::sort(srs.begin(), srs.end(), [](const QSharedPointer<SR>& a, const QSharedPointer<SR>& b) { return a->OpaqueRef() < b->OpaqueRef(); });
    return srs;
}

void PhysicalStorageTabPage::populateStorage()
{
    this->ui->titleLabel->setText("Storage Repositories");

    QTableWidget* table = this->ui->storageTable;
    for (const QSharedPointer<SR>& sr : this->shownSRs())
    {
        const qint64 physicalSize = sr->PhysicalSize();
        const qint64 physicalUtilisation = sr->PhysicalUtilisation();

        // Calculate virtual allocation (sum of all VDI virtual_size in this SR)
        qint64 virtualAllocation = 0;
        const QList<QSharedPointer<VDI>> vdis = sr->GetVDIs();
        for (const QSharedPointer<VDI>& vdi : vdis)
        {
            if (vdi && vdi->IsValid())
                virtualAllocation += vdi->VirtualSize();
        }

        QString usageText = "N/A";
        double percent = 0;
        if (physicalSize > 0)
        {
            percent = (double)physicalUtilisation / (double)physicalSize * 100.0;
            usageText = Misc::FormatSize(physicalUtilisation) + " (" + QString::number(percent, 'f', 1) + "%)";
        }

        const int row = table->rowCount();
        table->insertRow(row);

        QTableWidgetItem* iconItem = new QTableWidgetItem();
        iconItem->setIcon(IconManager::instance().GetIconForSR(sr.data()));
        iconItem->setData(Qt::UserRole, sr->OpaqueRef()); // Store SR ref for context menu
        table->setItem(row, 0, iconItem);
        table->setItem(row, 1, new QTableWidgetItem(sr->GetName()));
        table->setItem(row, 2, new QTableWidgetItem(sr->GetDescription()));
        table->setItem(row, 3, new QTableWidgetItem(XenSearch::PropertyAccessors::EnumDisplayName(XenSearch::PropertyNames::sr_type, sr->GetType())));
        table->setItem(row, 4, new QTableWidgetItem(sr->IsShared() ? "Yes" : "No"));
        auto* usageItem = new SizeTableItem(usageText, qRound64(percent * 10)); // Sorted by the percentage, as in C#
        usageItem->setData(UsageBarDelegate::PercentRole, UsageBarDelegate::Percent(physicalUtilisation, physicalSize));
        table->setItem(row, 5, usageItem);
        table->setItem(row, 6, new SizeTableItem(Misc::FormatSize(physicalSize), physicalSize));
        table->setItem(row, 7, new SizeTableItem(Misc::FormatSize(virtualAllocation), virtualAllocation));
    }

    // Resize columns to content
    for (int i = 0; i < table->columnCount(); ++i)
        table->resizeColumnToContents(i);
}

void PhysicalStorageTabPage::updateButtonStates()
{
    MainWindow* mainWindow = this->getMainWindow();
    const QStringList selectedSrRefs = this->getSelectedSRRefs();
    const int selectionCount = selectedSrRefs.size();

    if (mainWindow)
    {
        NewSRCommand newSrCmd(mainWindow);
        this->ui->newSRButton->setEnabled(newSrCmd.CanRun());
    } else
    {
        this->ui->newSRButton->setEnabled(false);
    }

    bool canTrim = false;
    bool canShowProperties = false;

    if (mainWindow && this->m_connection && selectionCount == 1)
    {
        const QString selectedSrRef = selectedSrRefs.first();
        TrimSRCommand trimCmd(mainWindow);
        trimCmd.SetSelectionOverride({this->m_connection->GetCache()->ResolveObject<SR>(selectedSrRef)});
        canTrim = trimCmd.CanRun();

        StoragePropertiesCommand propsCmd(mainWindow);
        propsCmd.setTargetSR(selectedSrRef, this->m_connection);
        canShowProperties = propsCmd.CanRun();
    }
    else if (mainWindow && selectionCount > 1 && this->m_connection)
    {
        // Enable trim if at least one selected SR supports it and is attached.
        for (const QString& srRef : selectedSrRefs)
        {
            QSharedPointer<SR> sr = this->m_connection->GetCache()->ResolveObject<SR>(srRef);
            if (!sr || !sr->IsValid())
                continue;
            if (sr->SupportsTrim() && !sr->IsDetached())
            {
                canTrim = true;
                break;
            }
        }
        canShowProperties = false;
    }

    this->ui->trimButton->setEnabled(canTrim);
    this->ui->propertiesButton->setEnabled(canShowProperties);
}

QString PhysicalStorageTabPage::getSelectedSRRef() const
{
    const QStringList refs = this->getSelectedSRRefs();
    return refs.isEmpty() ? QString() : refs.first();
}

QStringList PhysicalStorageTabPage::getSelectedSRRefs() const
{
    QStringList refs;
    QList<QTableWidgetItem*> selectedItems = this->ui->storageTable->selectedItems();
    if (selectedItems.isEmpty())
        return refs;

    QSet<int> rows;
    for (QTableWidgetItem* item : selectedItems)
        rows.insert(item->row());

    for (int row : rows)
    {
        QTableWidgetItem* iconItem = this->ui->storageTable->item(row, 0);
        if (!iconItem)
            continue;
        const QString srRef = iconItem->data(Qt::UserRole).toString();
        if (!srRef.isEmpty())
            refs.append(srRef);
    }

    return refs;
}

MainWindow* PhysicalStorageTabPage::getMainWindow() const
{
    return qobject_cast<MainWindow*>(this->window());
}

void PhysicalStorageTabPage::onNewSRButtonClicked()
{
    MainWindow* mainWindow = this->getMainWindow();
    if (!mainWindow)
        return;

    NewSRCommand command(mainWindow);
    if (!command.CanRun())
    {
        QMessageBox::warning(this, tr("Cannot Create Storage Repository"), tr("Storage repository creation is not available right now."));
        return;
    }

    command.Run();
}

void PhysicalStorageTabPage::onTrimButtonClicked()
{
    const QStringList selectedSrRefs = this->getSelectedSRRefs();
    if (selectedSrRefs.isEmpty())
        return;

    MainWindow* mainWindow = this->getMainWindow();
    if (!mainWindow)
        return;

    QList<QSharedPointer<SR>> eligibleSrs;
    if (this->m_connection)
    {
        for (const QString& srRef : selectedSrRefs)
        {
            QSharedPointer<SR> sr = this->m_connection->GetCache()->ResolveObject<SR>(srRef);
            if (!sr || !sr->IsValid())
                continue;
            if (sr->SupportsTrim() && !sr->IsDetached())
                eligibleSrs.append(sr);
        }
    }

    if (eligibleSrs.isEmpty())
    {
        QMessageBox::warning(this, tr("Cannot Trim Storage Repository"), tr("The selected storage repository cannot be trimmed at this time."));
        return;
    }

    QString confirmationText;
    if (eligibleSrs.size() == 1)
    {
        confirmationText = tr("Are you sure you want to trim storage repository '%1'?")
                               .arg(eligibleSrs.first()->GetName());
    }
    else
    {
        confirmationText = tr("Are you sure you want to trim the selected storage repositories?");
    }

    QMessageBox confirm(this);
    confirm.setWindowTitle(tr("Trim Storage Repository"));
    confirm.setText(confirmationText);
    confirm.setInformativeText(tr("Trimming will reclaim freed space from the storage repository.\n\n"
                                  "This operation may take some time depending on the amount of space to reclaim.\n\n"
                                  "Do you want to continue?"));
    confirm.setIcon(QMessageBox::Question);
    confirm.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
    confirm.setDefaultButton(QMessageBox::Yes);

    if (confirm.exec() != QMessageBox::Yes)
        return;

    QList<AsyncOperation*> actions;
    for (const QSharedPointer<SR>& sr : eligibleSrs)
    {
        XenConnection* conn = sr ? sr->GetConnection() : nullptr;
        if (!conn || !conn->IsConnected())
            continue;

        SrTrimAction* action = new SrTrimAction(conn, sr, nullptr);
        actions.append(action);
    }

    if (actions.isEmpty())
        return;

    AsyncOperation* groupedAction = nullptr;
    if (actions.size() == 1)
    {
        groupedAction = actions.first();
    }
    else
    {
        groupedAction = new ParallelAction(
            QString(),
            tr("Reclaiming freed space..."),
            tr("Reclaim freed space completed"),
            actions,
            nullptr,
            false,
            false,
            ParallelAction::DEFAULT_MAX_PARALLEL_OPERATIONS,
            this);
    }

    ActionProgressDialog dialog(groupedAction, this);
    dialog.exec();
}

void PhysicalStorageTabPage::onPropertiesButtonClicked()
{
    QString srRef = this->getSelectedSRRef();
    if (srRef.isEmpty())
        return;

    MainWindow* mainWindow = this->getMainWindow();
    if (!mainWindow)
        return;

    StoragePropertiesCommand command(mainWindow);
    command.setTargetSR(srRef, this->m_connection);

    if (!command.CanRun())
        return;

    command.Run();
}

void PhysicalStorageTabPage::onStorageTableCustomContextMenuRequested(const QPoint& pos)
{
    MainWindow* mainWindow = this->getMainWindow();
    if (!mainWindow)
        return;

    int row = this->ui->storageTable->rowAt(pos.y());
    if (row >= 0)
    {
        QItemSelectionModel* selectionModel = this->ui->storageTable->selectionModel();
        const bool rowSelected = selectionModel && selectionModel->isRowSelected(row, QModelIndex());
        if (rowSelected)
        {
            this->ui->storageTable->setCurrentCell(row, 0, QItemSelectionModel::NoUpdate);
        } else
        {
            this->ui->storageTable->setCurrentCell(row, 0, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        }
    }

    const QStringList selectedSrRefs = this->getSelectedSRRefs();
    const int selectionCount = selectedSrRefs.size();

    QMenu menu(this);

    if (this->ui->storageTable->rowCount() > 0)
    {
        QAction* copyCsvAction = menu.addAction(tr("Copy to CSV"));
        connect(copyCsvAction, &QAction::triggered, this, [this]()
        {
            TableClipboardUtils::CopyTableCsvToClipboard(this->ui->storageTable);
        });
        menu.addSeparator();
    }

    NewSRCommand newCmd(mainWindow);
    QAction* newAction = menu.addAction(tr("New Storage Repository..."));
    newAction->setEnabled(newCmd.CanRun());
    connect(newAction, &QAction::triggered, this, [mainWindow]()
    {
        NewSRCommand cmd(mainWindow);
        if (cmd.CanRun())
            cmd.Run();
    });

    if (selectionCount >= 1)
    {
        bool canTrim = false;
        if (this->m_connection)
        {
            for (const QString& srRef : selectedSrRefs)
            {
                QSharedPointer<SR> sr = this->m_connection->GetCache()->ResolveObject<SR>(srRef);
                if (!sr || !sr->IsValid())
                    continue;
                if (sr->SupportsTrim() && !sr->IsDetached())
                {
                    canTrim = true;
                    break;
                }
            }
        }

        QAction* trimAction = menu.addAction(tr("Reclaim Freed Space..."));
        trimAction->setEnabled(canTrim);
        connect(trimAction, &QAction::triggered, this, &PhysicalStorageTabPage::onTrimButtonClicked);

        if (selectionCount == 1)
        {
            const QString srRef = selectedSrRefs.first();

            DetachSRCommand detachCmd(mainWindow);
            const QSharedPointer<SR> sr = this->m_connection ? this->m_connection->GetCache()->ResolveObject<SR>(srRef) : QSharedPointer<SR>();
            detachCmd.SetSelectionOverride({sr});
            QAction* detachAction = menu.addAction(tr("Detach Storage Repository"));
            detachAction->setEnabled(detachCmd.CanRun());
            connect(detachAction, &QAction::triggered, this, [mainWindow, sr]()
            {
                DetachSRCommand cmd(mainWindow);
                cmd.SetSelectionOverride({sr});
                if (cmd.CanRun())
                    cmd.Run();
            });

            StoragePropertiesCommand propsCmd(mainWindow);
            propsCmd.setTargetSR(srRef, this->m_connection);
            QAction* propsAction = menu.addAction(tr("Properties..."));
            propsAction->setEnabled(propsCmd.CanRun());
            XenConnection *cn = this->m_connection;
            connect(propsAction, &QAction::triggered, this, [mainWindow, srRef, cn]()
            {
                StoragePropertiesCommand cmd(mainWindow);
                cmd.setTargetSR(srRef, cn);
                if (cmd.CanRun())
                    cmd.Run();
            });
        }
    }

    menu.exec(this->ui->storageTable->mapToGlobal(pos));
}

void PhysicalStorageTabPage::onStorageTableSelectionChanged()
{
    // Update button states when selection changes
    this->updateButtonStates();
}

void PhysicalStorageTabPage::onStorageTableDoubleClicked(const QModelIndex& index)
{
    Q_UNUSED(index);
    
    // Double-click opens properties (matches C# behavior)
    QString srRef = this->getSelectedSRRef();
    if (!srRef.isEmpty())
    {
        this->onPropertiesButtonClicked();
    }
}
