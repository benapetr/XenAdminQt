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
#include <QHeaderView>
#include <QMenu>
#include <QMessageBox>
#include <QTimer>
#include <QSet>
#include "xenlib/xencache.h"
#include "xenlib/utils/misc.h"
#include "xenlib/xen/network/connection.h"
#include "xenlib/xen/pbd.h"
#include "xenlib/xen/vbd.h"
#include "xenlib/xen/vdi.h"
#include "xenlib/xen/vm.h"
#include "xenlib/xen/actions/sr/srrefreshaction.h"
#include "xenlib/xen/sr.h"
#include "srstoragetabpage.h"
#include "ui_srstoragetabpage.h"
#include "dialogs/movevirtualdiskdialog.h"
#include "dialogs/vdipropertiesdialog.h"
#include "commands/command.h"
#include "commands/storage/addvirtualdiskcommand.h"
#include "commands/storage/deletevirtualdiskcommand.h"
#include "mainwindow.h"
#include "settingsmanager.h"
#include "../widgets/tableclipboardutils.h"
#include <memory>

namespace
{
class SizeTableWidgetItem : public QTableWidgetItem
{
    public:
        explicit SizeTableWidgetItem(const QString& text, qint64 sizeBytes) : QTableWidgetItem(text)
        {
            this->setData(Qt::UserRole, sizeBytes);
        }

        bool operator<(const QTableWidgetItem& other) const override
        {
            return this->data(Qt::UserRole).toLongLong() < other.data(Qt::UserRole).toLongLong();
        }
    };
}

SrStorageTabPage::SrStorageTabPage(QWidget* parent) : BaseTabPage(parent), ui(new Ui::SrStorageTabPage)
{
    this->ui->setupUi(this);
    this->ui->storageTable->horizontalHeader()->setStretchLastSection(true);
    this->ui->storageTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    this->ui->storageTable->setSortingEnabled(true);
    this->ui->storageTable->horizontalHeader()->setSortIndicatorShown(true);

    connect(this->ui->storageTable, &QTableWidget::customContextMenuRequested, this, &SrStorageTabPage::onStorageTableCustomContextMenuRequested);
    connect(this->ui->storageTable, &QTableWidget::itemSelectionChanged, this, &SrStorageTabPage::onStorageTableSelectionChanged);
    connect(this->ui->storageTable, &QTableWidget::doubleClicked, this, &SrStorageTabPage::onStorageTableDoubleClicked);

    connect(this->ui->addButton, &QPushButton::clicked, this, &SrStorageTabPage::onAddButtonClicked);
    connect(this->ui->rescanButton, &QPushButton::clicked, this, &SrStorageTabPage::onRescanButtonClicked);
    connect(this->ui->moveButton, &QPushButton::clicked, this, &SrStorageTabPage::onMoveButtonClicked);
    connect(this->ui->deleteButton, &QPushButton::clicked, this, &SrStorageTabPage::onDeleteButtonClicked);
    connect(this->ui->editButton, &QPushButton::clicked, this, &SrStorageTabPage::onEditButtonClicked);

    this->updateButtonStates();

    this->refreshOnChangesOf({XenObjectType::VDI, XenObjectType::VBD});
}

SrStorageTabPage::~SrStorageTabPage()
{
    delete this->ui;
}

bool SrStorageTabPage::IsApplicableForObjectType(XenObjectType objectType) const
{
    return objectType == XenObjectType::SR;
}

void SrStorageTabPage::SetObject(QSharedPointer<XenObject> object)
{
    BaseTabPage::SetObject(object);
}

QSharedPointer<SR> SrStorageTabPage::GetSR()
{
    return qSharedPointerDynamicCast<SR>(this->m_object);
}

bool SrStorageTabPage::isRelated(XenObjectType type, const QString& ref) const
{
    XenCache* cache = this->m_object->GetCache();
    const QSharedPointer<VBD> vbd = type == XenObjectType::VBD ? cache->ResolveObject<VBD>(ref) : QSharedPointer<VBD>();
    const QSharedPointer<VDI> vdi = vbd ? vbd->GetVDI() : cache->ResolveObject<VDI>(ref);
    return vdi && vdi->SRRef() == this->m_object->OpaqueRef();
}

void SrStorageTabPage::refreshContent()
{
    if (!this->GetSR())
    {
        this->ui->storageTable->setRowCount(0);
        this->updateButtonStates();
        return;
    }

    this->populateSRStorage();
    this->updateButtonStates();
}

void SrStorageTabPage::populateSRStorage()
{
    this->ui->titleLabel->setText("Virtual Disks");

    QSharedPointer<SR> sr = this->GetSR();
    if (!sr)
        return;

    const QList<QSharedPointer<VDI>> vdis = sr->GetVDIs();
    const TableClipboardUtils::SortState sortState = TableClipboardUtils::CaptureSortState(this->ui->storageTable);

    this->ui->storageTable->setRowCount(0);
    this->ui->storageTable->setColumnCount(5);
    this->ui->storageTable->setHorizontalHeaderLabels(QStringList() << "Name" << "Description" << "Size" << "VM" << "CBT");
    this->ui->storageTable->setSortingEnabled(false);

    const bool showHidden = SettingsManager::instance().GetShowHiddenObjects();
    for (const QSharedPointer<VDI>& vdi : vdis)
    {
        // C# VDIsDataGridViewBuilder.GetCurrentData: Show() leaves out missing and unmanaged
        // disks, such as the "base copy" parents of a VHD chain
        if (!vdi || !vdi->IsValid() || !vdi->Show(showHidden))
            continue;

        bool isSnapshot = vdi->IsSnapshot();
        QVariantMap smConfig = vdi->SMConfig();
        if (isSnapshot || smConfig.contains("base_mirror"))
        {
            continue;
        }

        QString vdiName = vdi->GetName();
        QString vdiDescription = vdi->GetDescription();

        qint64 virtualSize = vdi->VirtualSize();
        QString sizeText = Misc::FormatSize(virtualSize);

        QStringList vmNames;
        const QList<QSharedPointer<VBD>> vbds = vdi->GetVBDs();
        for (const QSharedPointer<VBD>& vbd : vbds)
        {
            if (!vbd)
                continue;

            QSharedPointer<VM> vm = vbd->GetVM();
            if (vm && vm->IsValid())
            {
                QString vmName = vm->GetName();
                if (!vmNames.contains(vmName))
                {
                    vmNames.append(vmName);
                }
            }
        }

        QString vmString = vmNames.isEmpty() ? "-" : vmNames.join(", ");

        bool cbtEnabled = vdi->IsCBTEnabled();
        QString cbtStatus = cbtEnabled ? "Enabled" : "-";

        int row = this->ui->storageTable->rowCount();
        this->ui->storageTable->insertRow(row);

        QTableWidgetItem* nameItem = new QTableWidgetItem(vdiName);
        nameItem->setData(Qt::UserRole, vdi->OpaqueRef());
        this->ui->storageTable->setItem(row, 0, nameItem);
        this->ui->storageTable->setItem(row, 1, new QTableWidgetItem(vdiDescription));
        this->ui->storageTable->setItem(row, 2, new SizeTableWidgetItem(sizeText, virtualSize));
        this->ui->storageTable->setItem(row, 3, new QTableWidgetItem(vmString));
        this->ui->storageTable->setItem(row, 4, new QTableWidgetItem(cbtStatus));
    }

    TableClipboardUtils::RestoreSortState(this->ui->storageTable, sortState, 0, Qt::AscendingOrder);

    for (int i = 0; i < this->ui->storageTable->columnCount(); ++i)
    {
        this->ui->storageTable->resizeColumnToContents(i);
    }
}

QString SrStorageTabPage::getSelectedVDIRef() const
{
    const QStringList selected = this->getSelectedVDIRefs();
    if (selected.isEmpty())
        return QString();

    return selected.first();
}

QStringList SrStorageTabPage::getSelectedVDIRefs() const
{
    QStringList refs;
    QSet<QString> seen;
    const QList<QTableWidgetSelectionRange> ranges = this->ui->storageTable->selectedRanges();

    for (const QTableWidgetSelectionRange& range : ranges)
    {
        for (int row = range.topRow(); row <= range.bottomRow(); ++row)
        {
            QTableWidgetItem* item = this->ui->storageTable->item(row, 0);
            if (!item)
                continue;

            const QString ref = item->data(Qt::UserRole).toString();
            if (ref.isEmpty() || seen.contains(ref))
                continue;

            seen.insert(ref);
            refs.append(ref);
        }
    }

    return refs;
}

QSharedPointer<VDI> SrStorageTabPage::getSelectedVDI() const
{
    if (!this->m_connection)
        return QSharedPointer<VDI>();

    const QString vdiRef = this->getSelectedVDIRef();
    if (vdiRef.isEmpty())
        return QSharedPointer<VDI>();

    return this->m_connection->GetCache()->ResolveObject<VDI>(vdiRef);
}

QList<QSharedPointer<VDI>> SrStorageTabPage::getSelectedVDIs() const
{
    QList<QSharedPointer<VDI>> vdis;
    if (!this->m_connection || !this->m_connection->GetCache())
        return vdis;

    const QStringList refs = this->getSelectedVDIRefs();
    vdis.reserve(refs.size());

    for (const QString& ref : refs)
    {
        QSharedPointer<VDI> vdi = this->m_connection->GetCache()->ResolveObject<VDI>(ref);
        if (vdi && vdi->IsValid())
            vdis.append(vdi);
    }

    return vdis;
}

bool SrStorageTabPage::canMoveVDIs(const QList<QSharedPointer<VDI>>& vdis) const
{
    if (vdis.isEmpty())
        return false;

    QList<QSharedPointer<XenObject>> selection;
    selection.reserve(vdis.size());
    for (const QSharedPointer<VDI>& vdi : vdis)
    {
        if (!vdi || !vdi->IsValid())
            return false;
        selection.append(vdi);
    }

    std::unique_ptr<Command> moveCommand(MoveVirtualDiskDialog::MoveMigrateCommand(MainWindow::instance(), selection));
    return moveCommand && moveCommand->CanRun();
}

bool SrStorageTabPage::canDeleteVDIs(const QList<QSharedPointer<VDI>>& vdis) const
{
    if (vdis.isEmpty())
        return false;

    QList<QSharedPointer<XenObject>> selection;
    selection.reserve(vdis.size());
    for (const QSharedPointer<VDI>& vdi : vdis)
    {
        if (!vdi || !vdi->IsValid())
            return false;
        selection.append(vdi);
    }

    DeleteVirtualDiskCommand deleteCommand(MainWindow::instance(), nullptr);
    deleteCommand.SetAllowMultipleVBDDelete(true);
    deleteCommand.SetAllowRunningVMDelete(false);
    deleteCommand.SetSelectionOverride(selection);
    return deleteCommand.CanRun();
}

void SrStorageTabPage::updateButtonStates()
{
    QSharedPointer<SR> sr = this->GetSR();
    const QStringList selectedRefs = this->getSelectedVDIRefs();
    const bool hasSelection = !selectedRefs.isEmpty();
    const bool hasSingleSelection = selectedRefs.size() == 1;
    const QList<QSharedPointer<VDI>> selectedVdis = hasSelection ? this->getSelectedVDIs() : QList<QSharedPointer<VDI>>();
    const bool allSelectedResolved = selectedVdis.size() == selectedRefs.size();
    bool srAvailable = sr && sr->IsValid();

    const QStringList srAllowedOps = sr ? sr->AllowedOperations() : QStringList();
    bool srLocked = srAllowedOps.isEmpty();

    bool srDetached = true;
    if (sr)
    {
        const QList<QSharedPointer<PBD>> pbds = sr->GetPBDs();
        for (const QSharedPointer<PBD>& pbd : pbds)
        {
            if (pbd && pbd->IsCurrentlyAttached())
            {
                srDetached = false;
                break;
            }
        }
    }

    this->ui->rescanButton->setEnabled(srAvailable && !srLocked && !srDetached);
    this->ui->addButton->setEnabled(srAvailable && !srLocked);
    this->ui->moveButton->setEnabled(this->canMoveVDIs(selectedVdis));

    if (hasSingleSelection && this->m_connection)
    {
        QSharedPointer<VDI> vdi = this->getSelectedVDI();
        bool isSnapshot = vdi && vdi->IsSnapshot();
        bool vdiLocked = !vdi || vdi->IsLocked();
        this->ui->editButton->setEnabled(!isSnapshot && !vdiLocked && !srLocked);
    } else
    {
        this->ui->editButton->setEnabled(false);
    }
    this->ui->deleteButton->setEnabled(hasSelection && allSelectedResolved && this->canDeleteVDIs(selectedVdis));
}

void SrStorageTabPage::onRescanButtonClicked()
{
    if (!this->m_object || !this->m_object->IsConnected())
        return;

    SrRefreshAction* action = new SrRefreshAction(this->m_object->GetConnection(), this->m_object->OpaqueRef());
    action->RunAsync(true);

    this->requestSrRefresh(2000);
}

void SrStorageTabPage::onAddButtonClicked()
{
    QSharedPointer<SR> sr = this->GetSR();
    if (!sr)
        return;

    AddVirtualDiskCommand command(MainWindow::instance(), this);
    command.SetSelectionOverride(QList<QSharedPointer<XenObject>>{sr});
    if (!command.CanRun())
        return;
    command.Run();
}

void SrStorageTabPage::onMoveButtonClicked()
{
    const QList<QSharedPointer<VDI>> vdis = this->getSelectedVDIs();
    if (vdis.isEmpty())
        return;

    QList<QSharedPointer<XenObject>> selection;
    selection.reserve(vdis.size());
    for (const QSharedPointer<VDI>& vdi : vdis)
        selection.append(vdi);

    std::unique_ptr<Command> moveCommand(MoveVirtualDiskDialog::MoveMigrateCommand(MainWindow::instance(), selection, this));
    if (!moveCommand || !moveCommand->CanRun())
        return;

    moveCommand->Run();
    this->requestSrRefresh(1000);
}

void SrStorageTabPage::onDeleteButtonClicked()
{
    const QStringList selectedRefs = this->getSelectedVDIRefs();
    if (selectedRefs.isEmpty())
        return;

    const QList<QSharedPointer<VDI>> selectedVdis = this->getSelectedVDIs();
    if (selectedVdis.size() != selectedRefs.size())
        return;

    QList<QSharedPointer<XenObject>> selection;
    selection.reserve(selectedVdis.size());
    for (const QSharedPointer<VDI>& vdi : selectedVdis)
    {
        if (vdi && vdi->IsValid())
            selection.append(vdi);
    }
    if (selection.isEmpty())
        return;

    DeleteVirtualDiskCommand command(MainWindow::instance(), this);
    command.SetAllowMultipleVBDDelete(true);
    command.SetAllowRunningVMDelete(false);
    command.SetSelectionOverride(selection);
    if (!command.CanRun())
        return;
    command.Run();

    this->requestSrRefresh(1000);
}

void SrStorageTabPage::onEditButtonClicked()
{
    QSharedPointer<VDI> vdi = this->getSelectedVDI();
    if (!vdi || !vdi->IsValid())
        return;

    VdiPropertiesDialog dialog(vdi, this);
    if (dialog.exec() != QDialog::Accepted)
        return;

    this->requestSrRefresh();
}

void SrStorageTabPage::onStorageTableSelectionChanged()
{
    this->updateButtonStates();
}

void SrStorageTabPage::onStorageTableDoubleClicked(const QModelIndex& index)
{
    Q_UNUSED(index);

    if (this->ui->editButton->isEnabled())
    {
        this->onEditButtonClicked();
    }
}

void SrStorageTabPage::onStorageTableCustomContextMenuRequested(const QPoint& pos)
{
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

    QAction* rescanAction = menu.addAction(tr("Rescan"));
    rescanAction->setEnabled(this->ui->rescanButton->isEnabled());
    connect(rescanAction, &QAction::triggered, this, &SrStorageTabPage::onRescanButtonClicked);

    QAction* addAction = menu.addAction(tr("Add Virtual Disk..."));
    addAction->setEnabled(this->ui->addButton->isEnabled());
    connect(addAction, &QAction::triggered, this, &SrStorageTabPage::onAddButtonClicked);

    QAction* moveAction = menu.addAction(tr("Move Virtual Disk..."));
    moveAction->setEnabled(this->ui->moveButton->isEnabled());
    connect(moveAction, &QAction::triggered, this, &SrStorageTabPage::onMoveButtonClicked);

    QAction* deleteAction = menu.addAction(tr("Delete Virtual Disk..."));
    deleteAction->setEnabled(this->ui->deleteButton->isEnabled());
    connect(deleteAction, &QAction::triggered, this, &SrStorageTabPage::onDeleteButtonClicked);

    menu.addSeparator();

    QAction* editAction = menu.addAction(tr("Properties..."));
    editAction->setEnabled(this->ui->editButton->isEnabled());
    connect(editAction, &QAction::triggered, this, &SrStorageTabPage::onEditButtonClicked);

    menu.exec(this->ui->storageTable->mapToGlobal(pos));
}

void SrStorageTabPage::requestSrRefresh(int delayMs)
{
    if (!this->m_object || !this->m_object->IsConnected())
        return;

    auto request = [this]()
    {
        SrRefreshAction* action = new SrRefreshAction(this->m_object->GetConnection(), this->m_object->OpaqueRef());
        action->RunAsync(true);
    };

    if (delayMs <= 0)
        request();
    else
        QTimer::singleShot(delayMs, this, request);
}
