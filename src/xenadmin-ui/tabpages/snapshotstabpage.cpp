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

#include <QDateTime>
#include <QDebug>
#include <QMessageBox>
#include <QScrollBar>
#include <QMenu>
#include <QActionGroup>
#include <QHeaderView>
#include <QSet>
#include <QPainter>
#include <memory>
#include "snapshotstabpage.h"
#include "ui_snapshotstabpage.h"
#include "../mainwindow.h"
#include "../widgets/sizetableitem.h"
#include "../widgets/tableclipboardutils.h"
#include "../commands/vm/takesnapshotcommand.h"
#include "../commands/vm/deletesnapshotcommand.h"
#include "../commands/vm/reverttosnapshotcommand.h"
#include "../commands/vm/newtemplatefromsnapshotcommand.h"
#include "../commands/vm/exportsnapshotastemplatecommand.h"
#include "../commands/vm/newvmfromsnapshotcommand.h"
#include "../dialogs/snapshotpropertiesdialog.h"
#include "../controls/snapshottreeview.h"
#include "xenlib/operations/operationmanager.h"
#include "xenlib/xen/actions/delegatedasyncoperation.h"
#include "xenlib/xen/actions/vm/vmsnapshotdeleteaction.h"
#include "xenlib/xen/actions/vm/vmsnapshotrevertaction.h"
#include "xenlib/xen/session.h"
#include "xenlib/xencache.h"
#include "xenlib/xen/actions/vm/vmsnapshotcreateaction.h"
#include "xenlib/xen/xenapi/xenapi_Blob.h"
#include "xenlib/xen/vbd.h"
#include "xenlib/xen/vdi.h"
#include "xenlib/xen/vm.h"
#include "xenlib/xen/vmss.h"
#include "xenlib/xen/host.h"
#include "xenlib/xen/pool.h"
#include "xenlib/xen/actions/gpu/gpuhelpers.h"
#include "xenlib/utils/misc.h"
#include "../commands/vm/assigntogroupmenu.h"

QHash<QString, SnapshotsTabPage::SnapshotsView> SnapshotsTabPage::s_viewByVmRef;

SnapshotsTabPage::SnapshotsTabPage(QWidget* parent) : BaseTabPage(parent), ui(new Ui::SnapshotsTabPage)
{
    this->ui->setupUi(this);

    // Enable context menu
    this->ui->snapshotTree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(this->ui->snapshotTree, &QListWidget::customContextMenuRequested, this, &SnapshotsTabPage::onSnapshotContextMenu);

    // Connect signals
    connect(this->ui->takeSnapshotButton, &QPushButton::clicked, this, &SnapshotsTabPage::onTakeSnapshot);
    connect(this->ui->deleteSnapshotButton, &QPushButton::clicked, this, &SnapshotsTabPage::onDeleteSnapshot);
    connect(this->ui->revertButton, &QPushButton::clicked, this, &SnapshotsTabPage::onRevertToSnapshot);
    connect(this->ui->snapshotTree, &QListWidget::itemSelectionChanged, this, &SnapshotsTabPage::onSnapshotSelectionChanged);
    connect(this->ui->snapshotTable, &QTableWidget::itemSelectionChanged, this, &SnapshotsTabPage::onSnapshotSelectionChanged);
    connect(this->ui->propertiesButton, &QPushButton::clicked, this, [this]()
    {
        QString snapshotRef = this->selectedSnapshotRef();
        if (snapshotRef.isEmpty() || !this->m_connection)
            return;
        QSharedPointer<VM> snapshot = this->m_connection->GetCache()->ResolveObject<VM>(XenObjectType::VM, snapshotRef);
        SnapshotPropertiesDialog dialog(snapshot, this);
        dialog.exec();
    });

    connect(this->ui->vmssLinkLabel, &QLabel::linkActivated, this, &SnapshotsTabPage::onVmssLinkClicked);

    this->ui->snapshotTable->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(this->ui->snapshotTable, &QTableWidget::customContextMenuRequested, this, &SnapshotsTabPage::onSnapshotContextMenu);

    this->ui->snapshotTable->horizontalHeader()->setStretchLastSection(true);
    this->ui->snapshotTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    this->ui->snapshotTable->horizontalHeader()->setSortIndicatorShown(true);
    this->ui->snapshotTable->verticalHeader()->setVisible(false);
    this->ui->snapshotTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    this->ui->snapshotTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    this->ui->snapshotTable->setSelectionMode(QAbstractItemView::ExtendedSelection);
    this->ui->snapshotTable->setSortingEnabled(true);
    this->ui->snapshotTree->setSelectionMode(QAbstractItemView::ExtendedSelection);

    auto* operationManager = OperationManager::instance();
    connect(operationManager, &OperationManager::recordAdded, this, &SnapshotsTabPage::onOperationRecordUpdated);
    connect(operationManager, &OperationManager::recordUpdated, this, &SnapshotsTabPage::onOperationRecordUpdated);
    connect(operationManager, &OperationManager::recordRemoved, this, &SnapshotsTabPage::onOperationRecordUpdated);

    QMenu* viewMenu = new QMenu(this);
    this->m_treeViewAction = viewMenu->addAction(tr("Tree View"));
    this->m_treeViewAction->setCheckable(true);
    this->m_treeViewAction->setChecked(true);
    this->m_listViewAction = viewMenu->addAction(tr("List View"));
    this->m_listViewAction->setCheckable(true);
    viewMenu->addSeparator();
    this->m_scheduledSnapshotsAction = viewMenu->addAction(tr("Scheduled snapshots"));
    this->m_scheduledSnapshotsAction->setCheckable(true);
    this->m_scheduledSnapshotsAction->setChecked(true);

    QActionGroup* viewGroup = new QActionGroup(this);
    viewGroup->addAction(this->m_treeViewAction);
    viewGroup->addAction(this->m_listViewAction);
    this->ui->viewButton->setMenu(viewMenu);

    connect(this->m_treeViewAction, &QAction::triggered, this, [this]() {
        this->setViewMode(SnapshotsView::TreeView);
    });
    connect(this->m_listViewAction, &QAction::triggered, this, [this]() {
        this->setViewMode(SnapshotsView::ListView);
    });
    connect(this->m_scheduledSnapshotsAction, &QAction::triggered, this, &SnapshotsTabPage::onScheduledSnapshotsToggled);

    this->m_sortByTypeAction = new QAction(tr("Type"), this);
    this->m_sortByNameAction = new QAction(tr("Name"), this);
    this->m_sortByCreatedAction = new QAction(tr("Created"), this);
    this->m_sortBySizeAction = new QAction(tr("Size"), this);

    connect(this->m_sortByTypeAction, &QAction::triggered, this, [this]() {
        this->ui->snapshotTable->sortItems(0, Qt::AscendingOrder);
    });
    connect(this->m_sortByNameAction, &QAction::triggered, this, [this]() {
        this->ui->snapshotTable->sortItems(1, Qt::AscendingOrder);
    });
    connect(this->m_sortByCreatedAction, &QAction::triggered, this, [this]() {
        this->ui->snapshotTable->sortItems(2, Qt::AscendingOrder);
    });
    connect(this->m_sortBySizeAction, &QAction::triggered, this, [this]() {
        this->ui->snapshotTable->sortItems(3, Qt::AscendingOrder);
    });

    this->updateButtonStates();
    this->showDisabledDetails();
}

SnapshotsTabPage::~SnapshotsTabPage()
{
    delete this->ui;
}

void SnapshotsTabPage::removeObject()
{
    if (!this->m_connection)
        return;

    XenCache* cache = this->m_connection->GetCache();
    disconnect(cache, &XenCache::objectChanged, this, &SnapshotsTabPage::onCacheObjectChanged);
}

void SnapshotsTabPage::updateObject()
{
    this->m_vm = qSharedPointerDynamicCast<VM>(this->m_object);
    if (!this->m_vm)
        return;
    XenCache* cache = this->m_vm->GetCache();
    connect(cache, &XenCache::objectChanged, this, &SnapshotsTabPage::onCacheObjectChanged, Qt::UniqueConnection);
    this->setViewMode(this->s_viewByVmRef.value(this->m_vm->OpaqueRef(), SnapshotsView::TreeView));
}

bool SnapshotsTabPage::IsApplicableForObjectType(XenObjectType objectType) const
{
    // Snapshots are only applicable to VMs
    return objectType == XenObjectType::VM;
}

void SnapshotsTabPage::refreshContent()
{
    if (this->m_object.isNull() || this->m_object->GetObjectType() != XenObjectType::VM)
    {
        this->ui->snapshotTree->Clear();
        this->ui->snapshotTable->setRowCount(0);
        this->updateButtonStates();
        return;
    }

    this->setViewMode(this->s_viewByVmRef.value(this->m_object->OpaqueRef(), SnapshotsView::TreeView));

    this->refreshVmssPanel();
    this->populateSnapshotTree();
    this->updateButtonStates();
    this->updateDetailsPanel(true);
    this->updateSpinningIcon();
}

void SnapshotsTabPage::populateSnapshotTree()
{
    const TableClipboardUtils::SortState sortState = TableClipboardUtils::CaptureSortState(this->ui->snapshotTable);
    this->ui->snapshotTable->setSortingEnabled(false);

    SnapshotTreeView* tree = this->ui->snapshotTree;
    QString selectedRef;
    if (const QListWidgetItem* selectedItem = tree->selectedItems().value(0))
        selectedRef = selectedItem->data(Qt::UserRole).toString();
    const QPoint scrolled(tree->horizontalScrollBar()->value(), tree->verticalScrollBar()->value());
    tree->setUpdatesEnabled(false);
    tree->Clear();
    this->ui->snapshotTable->setRowCount(0);

    if (!this->m_vm || !this->m_connection || !this->m_connection->GetCache())
    {
        TableClipboardUtils::RestoreSortState(this->ui->snapshotTable, sortState);
        tree->setUpdatesEnabled(true);
        return;
    }

    const QStringList snapshotRefs = this->m_vm->GetSnapshotRefs();
    if (snapshotRefs.isEmpty())
    {
        TableClipboardUtils::RestoreSortState(this->ui->snapshotTable, sortState);
        tree->setUpdatesEnabled(true);
        return;
    }

    XenCache* cache = this->m_connection->GetCache();
    QHash<QString, QSharedPointer<VM>> snapshots;
    QSet<QString> snapshotRefSet;

    for (const QString& snapshotRef : snapshotRefs)
    {
        if (snapshotRef.isEmpty())
            continue;

        QSharedPointer<VM> snapshot = cache->ResolveObject<VM>(XenObjectType::VM, snapshotRef);
        if (!snapshot || !snapshot->IsSnapshot())
            continue;

        snapshots.insert(snapshotRef, snapshot);
        snapshotRefSet.insert(snapshotRef);
    }

    if (snapshots.isEmpty())
    {
        TableClipboardUtils::RestoreSortState(this->ui->snapshotTable, sortState);
        tree->setUpdatesEnabled(true);
        return;
    }

    int row = 0;
    for (auto it = snapshots.constBegin(); it != snapshots.constEnd(); ++it)
    {
        const QString snapshotRef = it.key();
        const QSharedPointer<VM>& snapshot = it.value();
        if (!this->shouldShowSnapshot(snapshot))
            continue;

        const QString powerState = snapshot ? snapshot->GetPowerState() : QString();
        const bool isSuspended = powerState == "Suspended";
        const QString typeText = isSuspended ? tr("Disk and memory") : tr("Disks only");

        QString createdText;
        const QDateTime snapshotTime = snapshot ? snapshot->SnapshotTime() : QDateTime();
        if (snapshotTime.isValid())
        {
            QDateTime dt = snapshotTime.toLocalTime().addSecs(this->m_connection->GetServerTimeOffsetSeconds());
            createdText = dt.toString("yyyy-MM-dd HH:mm:ss");
        }
        else if (snapshot)
        {
            const QString timestamp = snapshot->GetData().value("snapshot_time").toString();
            if (!timestamp.isEmpty())
                createdText = timestamp;
        }

        QString nameText = snapshot ? snapshot->GetName() : QString();
        if (nameText.isEmpty())
            nameText = tr("Unnamed Snapshot");

        this->ui->snapshotTable->insertRow(row);
        QTableWidgetItem* typeItem = new QTableWidgetItem(typeText);
        QTableWidgetItem* nameItem = new QTableWidgetItem(nameText);
        QTableWidgetItem* createdItem = new QTableWidgetItem(createdText);
        const qint64 sizeBytes = snapshot ? this->snapshotSizeBytes(snapshot) : 0;
        QTableWidgetItem* sizeItem = new SizeTableItem(this->formatSize(sizeBytes), sizeBytes);

        const QStringList tags = snapshot ? snapshot->GetTags() : QStringList();
        QTableWidgetItem* tagsItem = new QTableWidgetItem(tags.join(", "));

        typeItem->setData(Qt::UserRole, snapshotRef);
        nameItem->setData(Qt::UserRole, snapshotRef);
        createdItem->setData(Qt::UserRole, snapshotRef);
        sizeItem->setData(Qt::UserRole, snapshotRef);
        tagsItem->setData(Qt::UserRole, snapshotRef);

        this->ui->snapshotTable->setItem(row, 0, typeItem);
        this->ui->snapshotTable->setItem(row, 1, nameItem);
        this->ui->snapshotTable->setItem(row, 2, createdItem);
        this->ui->snapshotTable->setItem(row, 3, sizeItem);
        this->ui->snapshotTable->setItem(row, 4, tagsItem);
        ++row;
    }

    QSet<QString> childRefs;
    QMultiHash<QString, QString> childrenByParent;
    for (auto it = snapshots.constBegin(); it != snapshots.constEnd(); ++it)
    {
        const QString parentRef = it.key();
        const QSharedPointer<VM>& snapshot = it.value();
        const QStringList children = snapshot ? snapshot->ChildrenRefs() : QStringList();
        for (const QString& childRef : children)
        {
            if (!snapshotRefSet.contains(childRef))
                continue;

            childrenByParent.insert(parentRef, childRef);
            childRefs.insert(childRef);
        }
    }

    QList<QString> roots;
    for (const QString& snapshotRef : snapshotRefSet)
    {
        if (!childRefs.contains(snapshotRef))
            roots.append(snapshotRef);
    }

    const QString vmName = this->m_vm ? this->m_vm->GetName() : QString();
    SnapshotIcon* rootIcon = new SnapshotIcon(vmName.isEmpty() ? tr("VM") : vmName, tr("Base"), nullptr, tree, SnapshotIcon::Template);
    tree->AddSnapshot(rootIcon);

    // Otherwise buildSnapshotTree() adds it to the snapshot that the VM is based on
    if (!snapshots.contains(this->m_vm->ParentRef()))
        this->addCurrentStateIcon(rootIcon);

    for (const QString& rootRef : roots)
    {
        this->buildSnapshotTree(rootRef, rootIcon, snapshots, childrenByParent);
    }

    TableClipboardUtils::RestoreSortState(this->ui->snapshotTable, sortState);
    tree->setUpdatesEnabled(true);
    if (!selectedRef.isEmpty())
    {
        for (int i = 0; i < tree->count(); ++i)
        {
            if (tree->item(i)->data(Qt::UserRole).toString() == selectedRef)
                tree->setCurrentItem(tree->item(i));
        }
    }
    if (tree->selectedItems().isEmpty())
        tree->setCurrentItem(rootIcon);
    tree->horizontalScrollBar()->setValue(scrolled.x());
    tree->verticalScrollBar()->setValue(scrolled.y());
    tree->update();
}

void SnapshotsTabPage::onTakeSnapshot()
{
    if (!this->m_vm)
        return;

    // Get main window to execute command
    QWidget* window = this->window();
    if (!window)
        return;

    MainWindow* mainWindow = qobject_cast<MainWindow*>(window);
    if (!mainWindow)
        return;

    TakeSnapshotCommand* cmd = new TakeSnapshotCommand(this->m_vm, mainWindow);
    cmd->Run();

    // No manual refresh needed - cache will be automatically updated via event polling
    // This matches C# behavior where SnapshotsPage relies on VM_BatchCollectionChanged events
}

void SnapshotsTabPage::onDeleteSnapshot()
{
    QList<QString> snapshotRefs = this->selectedSnapshotRefs();

    if (snapshotRefs.isEmpty())
    {
        return;
    }

    // Get main window to execute command
    QWidget* window = this->window();
    if (!window)
    {
        return;
    }

    MainWindow* mainWindow = qobject_cast<MainWindow*>(window);
    if (!mainWindow)
    {
        return;
    }

    if (snapshotRefs.size() == 1)
    {
        DeleteSnapshotCommand* cmd = new DeleteSnapshotCommand(snapshotRefs.first(), mainWindow);
        cmd->Run();
        return;
    }

    if (!this->m_connection || !this->m_connection->IsConnected())
    {
        QMessageBox::critical(this, tr("Delete Error"), tr("Not connected to XenServer."));
        return;
    }

    QMessageBox::StandardButton reply = QMessageBox::question(
        this,
        tr("Delete Snapshots"),
        tr("Are you sure you want to delete %1 snapshots?\n\nThis action cannot be undone.")
            .arg(snapshotRefs.size()),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);

    if (reply != QMessageBox::Yes)
        return;

    for (const QString& ref : snapshotRefs)
    {
        QSharedPointer<VM> snapshot = this->m_connection->GetCache()->ResolveObject<VM>(XenObjectType::VM, ref);
        if (!snapshot || !snapshot->IsValid())
        {
            qWarning() << "SnapshotsTabPage: Failed to resolve snapshot VM:" << ref;
            continue;
        }

        VMSnapshotDeleteAction* action = new VMSnapshotDeleteAction(snapshot, this);
        action->RunAsync(true);
    }
}

void SnapshotsTabPage::onRevertToSnapshot()
{
    this->revertToSnapshot(this->selectedSnapshotRef());
}

void SnapshotsTabPage::revertToSnapshot(const QString& snapshotRef)
{
    MainWindow* mainWindow = qobject_cast<MainWindow*>(this->window());
    if (!mainWindow || snapshotRef.isEmpty())
        return;

    RevertToSnapshotCommand cmd(snapshotRef, mainWindow);
    cmd.Run();
}

void SnapshotsTabPage::onSnapshotSelectionChanged()
{
    updateButtonStates();
    updateDetailsPanel();
    updateSpinningIcon();
}

void SnapshotsTabPage::onCacheObjectChanged(QSharedPointer<XenObject> object)
{
    if (!this->m_object || !object)
        return;

    if (this->m_object->GetObjectType() == XenObjectType::VM && this->cacheObjectAffectsSnapshots(object))
    {
        this->populateSnapshotTree();
        this->updateButtonStates();
        this->updateDetailsPanel(true);
        this->updateSpinningIcon();
    }

    const XenObjectType objectType = object->GetObjectType();
    if (this->m_object->GetObjectType() == XenObjectType::VM && (objectType == XenObjectType::VM || objectType == XenObjectType::VMSS))
        this->refreshVmssPanel();
}

bool SnapshotsTabPage::cacheObjectAffectsSnapshots(const QSharedPointer<XenObject>& object) const
{
    if (!this->m_vm || !object || object->OpaqueRef().isEmpty())
        return false;

    QSet<QString> vmRefs;
    vmRefs.insert(this->m_vm->OpaqueRef());
    for (const QString& snapshotRef : this->m_vm->GetSnapshotRefs())
    {
        if (!snapshotRef.isEmpty())
            vmRefs.insert(snapshotRef);
    }

    switch (object->GetObjectType())
    {
        case XenObjectType::VM:
            return vmRefs.contains(object->OpaqueRef());

        case XenObjectType::VBD:
        {
            QSharedPointer<VBD> vbd = qSharedPointerDynamicCast<VBD>(object);
            return vbd && vmRefs.contains(vbd->GetVMRef());
        }

        case XenObjectType::VDI:
        {
            QSharedPointer<VDI> vdi = qSharedPointerDynamicCast<VDI>(object);
            if (!vdi)
                return false;

            const QList<QSharedPointer<VBD>> vbds = vdi->GetVBDs();
            for (const QSharedPointer<VBD>& vbd : vbds)
            {
                if (vmRefs.contains(vbd->GetVMRef()))
                    return true;
            }
            return false;
        }

        default:
            return false;
    }
}

void SnapshotsTabPage::updateButtonStates()
{
    const QList<QString> refs = this->selectedSnapshotRefs();

    MainWindow* mainWindow = qobject_cast<MainWindow*>(this->window());

    bool canTake = false;
    if (!this->m_vm.isNull())
    {
        canTake = true;
        if (mainWindow)
        {
            TakeSnapshotCommand takeCmd(this->m_vm, mainWindow);
            canTake = takeCmd.CanRun();
        }
    }

    bool canDelete = false;
    bool canRevert = false;
    if (mainWindow && refs.size() == 1)
    {
        DeleteSnapshotCommand deleteCmd(refs.first(), mainWindow);
        RevertToSnapshotCommand revertCmd(refs.first(), mainWindow);
        canDelete = deleteCmd.CanRun();
        canRevert = revertCmd.CanRun();
    }
    else if (refs.size() > 1)
    {
        canDelete = this->canDeleteSnapshots(refs);
    }

    this->ui->takeSnapshotButton->setEnabled(canTake);
    this->ui->deleteSnapshotButton->setEnabled(canDelete);
    this->ui->revertButton->setEnabled(canRevert);
}

void SnapshotsTabPage::onOperationRecordUpdated(OperationManager::OperationRecord*)
{
    updateSpinningIcon();
}

void SnapshotsTabPage::updateDetailsPanel(bool force)
{
    QList<QString> refs = this->selectedSnapshotRefs();
    if (!this->m_connection || refs.isEmpty())
    {
        this->showDisabledDetails();
        return;
    }

    XenCache* cache = this->m_connection->GetCache();
    if (!cache)
    {
        this->showDisabledDetails();
        return;
    }

    QList<QSharedPointer<VM>> snapshots;
    for (const QString& ref : refs)
    {
        QSharedPointer<VM> snapshot = cache->ResolveObject<VM>(XenObjectType::VM, ref);
        if (snapshot && snapshot->IsSnapshot())
            snapshots.append(snapshot);
    }

    if (snapshots.isEmpty())
    {
        this->showDisabledDetails();
    }
    else if (snapshots.size() == 1)
    {
        this->showDetailsForSnapshot(snapshots.first(), force);
    }
    else
    {
        this->showDetailsForMultiple(snapshots);
    }
}

void SnapshotsTabPage::showDisabledDetails()
{
    this->ui->detailsGroupBox->setEnabled(false);
    this->ui->detailsGroupBox->setTitle(tr("Snapshot created on"));
    this->ui->snapshotNameLabel->clear();
    this->ui->descriptionValueLabel->clear();
    this->ui->modeValueLabel->clear();
    this->ui->sizeValueLabel->clear();
    this->ui->tagsValueLabel->clear();
    this->ui->folderValueLabel->clear();
    this->ui->customFieldTitleLabel1->clear();
    this->ui->customFieldValueLabel1->clear();
    this->ui->customFieldTitleLabel2->clear();
    this->ui->customFieldValueLabel2->clear();
    this->ui->propertiesButton->setEnabled(false);
    this->showScreenshot(QString());
}

void SnapshotsTabPage::showDetailsForSnapshot(const QSharedPointer<VM>& snapshot, bool force)
{
    (void) force;
    if (!snapshot)
    {
        this->showDisabledDetails();
        return;
    }
    this->ui->detailsGroupBox->setEnabled(true);

    QString createdText;
    const QDateTime snapshotTime = snapshot->SnapshotTime();
    if (snapshotTime.isValid())
    {
        QDateTime dt = snapshotTime.toLocalTime().addSecs(this->m_connection->GetServerTimeOffsetSeconds());
        createdText = dt.toString("yyyy-MM-dd HH:mm:ss");
    }
    else
    {
        const QString timestamp = snapshot->GetData().value("snapshot_time").toString();
        if (!timestamp.isEmpty())
            createdText = timestamp;
    }
    this->ui->detailsGroupBox->setTitle(tr("Snapshot created on %1").arg(createdText));

    QString nameText = snapshot->GetName();
    if (nameText.isEmpty())
        nameText = tr("Snapshot");
    this->ui->snapshotNameLabel->setText(nameText);

    const QString powerState = snapshot->GetPowerState();
    const bool isSuspended = powerState == "Suspended";
    this->ui->modeValueLabel->setText(isSuspended ? tr("Disks and memory") : tr("Disks only"));

    const QString description = snapshot->GetDescription();
    this->ui->descriptionValueLabel->setText(description.isEmpty() ? tr("<None>") : description);

    const qint64 sizeBytes = this->snapshotSizeBytes(snapshot);
    this->ui->sizeValueLabel->setText(sizeBytes > 0 ? this->formatSize(sizeBytes) : tr("<None>"));

    const QStringList tags = snapshot->GetTags();
    this->ui->tagsValueLabel->setText(tags.isEmpty() ? tr("<None>") : tags.join(", "));

    const QString folderPath = snapshot->GetFolderPath();
    this->ui->folderValueLabel->setText(folderPath.isEmpty() ? tr("<None>") : folderPath);

    const QVariantMap otherConfig = snapshot->GetOtherConfig();
    QList<QPair<QString, QString>> customFields;
    for (auto it = otherConfig.constBegin(); it != otherConfig.constEnd(); ++it)
    {
        if (!it.key().startsWith("XenCenter.CustomFields."))
            continue;
        QString name = it.key().mid(23);
        if (!name.isEmpty())
            customFields.append(qMakePair(name, it.value().toString()));
    }
    std::sort(customFields.begin(), customFields.end(), [](const auto& a, const auto& b) {
        return a.first.toLower() < b.first.toLower();
    });

    this->ui->customFieldTitleLabel1->clear();
    this->ui->customFieldValueLabel1->clear();
    this->ui->customFieldTitleLabel2->clear();
    this->ui->customFieldValueLabel2->clear();

    if (!customFields.isEmpty())
    {
        this->ui->customFieldTitleLabel1->setText(customFields.at(0).first + ":");
        this->ui->customFieldValueLabel1->setText(customFields.at(0).second);
        if (customFields.size() > 1)
        {
            this->ui->customFieldTitleLabel2->setText(customFields.at(1).first + ":");
            this->ui->customFieldValueLabel2->setText(customFields.at(1).second);
        }
    }

    this->showScreenshot(snapshot->Blobs().value(VMSnapshotCreateAction::VNC_SNAPSHOT_NAME).toString());
    this->ui->propertiesButton->setEnabled(true);
}

void SnapshotsTabPage::showScreenshot(const QString& blobRef)
{
    this->m_shownScreenshotRef = blobRef;
    if (blobRef.isEmpty() || !this->m_connection)
    {
        this->ui->screenshotLabel->setPixmap(this->noScreenshotPixmap());
        return;
    }

    // Details are refreshed often, so the last screenshot is kept
    if (blobRef == this->m_screenshotRef)
    {
        this->ui->screenshotLabel->setPixmap(this->m_screenshot);
        return;
    }

    this->m_screenshotRef = blobRef;
    this->m_screenshot = this->noScreenshotPixmap();
    this->ui->screenshotLabel->setPixmap(this->m_screenshot);

    const auto image = std::make_shared<QImage>();
    auto* op = new DelegatedAsyncOperation(this->m_connection, tr("Loading snapshot screenshot"), QString(), true,
                                           [blobRef, image](DelegatedAsyncOperation* self)
    {
        *image = QImage::fromData(XenAPI::Blob::load(self->GetSession(), blobRef), "JPEG");
    });

    const auto finish = [this, blobRef, image]()
    {
        if (blobRef != this->m_screenshotRef)
            return;

        if (image->isNull())
        {
            this->m_screenshotRef.clear(); // Try again the next time it is shown
            return;
        }
        this->m_screenshot = QPixmap::fromImage(*image);
        if (blobRef == this->m_shownScreenshotRef)
            this->ui->screenshotLabel->setPixmap(this->m_screenshot);
    };
    connect(op, &AsyncOperation::completed, this, finish);
    connect(op, &AsyncOperation::failed, this, finish);
    op->RunAsync(true);
}

void SnapshotsTabPage::showDetailsForMultiple(const QList<QSharedPointer<VM>>& snapshots)
{
    if (snapshots.isEmpty())
    {
        this->showDisabledDetails();
        return;
    }

    this->ui->detailsGroupBox->setEnabled(true);
    this->ui->snapshotNameLabel->setText(tr("%1 snapshots selected").arg(snapshots.size()));

    qint64 totalSize = 0;
    QStringList tags;
    QDateTime earliest = QDateTime::currentDateTime();
    QDateTime latest = QDateTime::fromSecsSinceEpoch(0);

    for (const QSharedPointer<VM>& snapshot : snapshots)
    {
        if (!snapshot)
            continue;
        totalSize += this->snapshotSizeBytes(snapshot);

        for (const QString& tag : snapshot->GetTags())
        {
            if (!tag.isEmpty() && !tags.contains(tag))
                tags.append(tag);
        }

        QDateTime dt = snapshot->SnapshotTime();
        if (dt.isValid())
        {
            dt = dt.toLocalTime().addSecs(this->m_connection->GetServerTimeOffsetSeconds());
            if (!earliest.isValid() || dt < earliest)
                earliest = dt;
            if (!latest.isValid() || dt > latest)
                latest = dt;
        }
    }

    QString rangeText;
    if (earliest.isValid() && latest.isValid())
        rangeText = tr("%1 - %2").arg(earliest.toString("yyyy-MM-dd HH:mm:ss"),
                                      latest.toString("yyyy-MM-dd HH:mm:ss"));
    this->ui->detailsGroupBox->setTitle(rangeText.isEmpty() ? tr("Snapshots") : rangeText);

    this->ui->descriptionValueLabel->setText(tr("<None>"));
    this->ui->modeValueLabel->setText(tr("<Multiple>"));
    this->ui->sizeValueLabel->setText(totalSize > 0 ? this->formatSize(totalSize) : tr("<None>"));
    this->ui->tagsValueLabel->setText(tags.isEmpty() ? tr("<None>") : tags.join(", "));
    this->ui->folderValueLabel->setText(tr("<Multiple>"));
    this->ui->customFieldTitleLabel1->clear();
    this->ui->customFieldValueLabel1->clear();
    this->ui->customFieldTitleLabel2->clear();
    this->ui->customFieldValueLabel2->clear();
    this->ui->propertiesButton->setEnabled(false);
    this->showScreenshot(QString());
}

QList<QString> SnapshotsTabPage::selectedSnapshotRefs() const
{
    QList<QString> refs;
    if (this->ui->viewStack->currentIndex() == 0)
    {
        for (QListWidgetItem* item : this->ui->snapshotTree->selectedItems())
        {
            auto* icon = dynamic_cast<SnapshotIcon*>(item);
            if (icon && icon->IsSelectable())
                refs.append(icon->data(Qt::UserRole).toString());
        }
    }
    else
    {
        QList<QTableWidgetItem*> selection = this->ui->snapshotTable->selectedItems();
        for (QTableWidgetItem* item : selection)
        {
            const QString ref = item->data(Qt::UserRole).toString();
            if (!ref.isEmpty() && !refs.contains(ref))
                refs.append(ref);
        }
    }
    return refs;
}

bool SnapshotsTabPage::canDeleteSnapshots(const QList<QString>& snapshotRefs) const
{
    if (snapshotRefs.isEmpty() || !this->m_connection)
        return false;

    XenCache* cache = this->m_connection->GetCache();
    if (!cache)
        return false;

    for (const QString& ref : snapshotRefs)
    {
        QSharedPointer<VM> snapshot = cache->ResolveObject<VM>(XenObjectType::VM, ref);
        if (!snapshot)
            return false;
        if (!snapshot->IsSnapshot())
            return false;
        if (!snapshot->CurrentOperations().isEmpty())
            return false;
        if (!snapshot->GetAllowedOperations().contains("destroy"))
            return false;
    }

    return true;
}

void SnapshotsTabPage::updateSpinningIcon()
{
    if (!this->ui->snapshotTree)
        return;

    bool spinning = false;
    QString message;

    const QList<OperationManager::OperationRecord*>& records = OperationManager::instance()->GetRecords();
    for (OperationManager::OperationRecord* record : records)
    {
        if (!record || !record->operation)
            continue;

        if (record->state == AsyncOperation::Completed ||
            record->state == AsyncOperation::Cancelled ||
            record->state == AsyncOperation::Failed)
        {
            continue;
        }

        QString candidateMessage;
        if (!isSpinningActionForCurrentVm(record->operation, &candidateMessage))
            continue;

        spinning = true;
        if (message.isEmpty())
            message = candidateMessage;
        if (candidateMessage == tr("Snapshotting..."))
            break; // Prefer snapshot create message if both are running.
    }

    this->ui->snapshotTree->ChangeVMToSpinning(spinning, message);
}

bool SnapshotsTabPage::isSpinningActionForCurrentVm(AsyncOperation* operation, QString* message) const
{
    if (!operation || this->m_object.isNull() || this->m_object->GetObjectType() != XenObjectType::VM)
        return false;

    if (qobject_cast<VMSnapshotCreateAction*>(operation))
    {
        // VMSnapshotCreateAction takes VM directly, check snapshot result instead
        // Compare with parent VM after snapshot is created
        if (message)
            *message = tr("Snapshotting...");
        return true;
    }

    if (qobject_cast<VMSnapshotRevertAction*>(operation))
    {
        // VMSnapshotRevertAction takes snapshot, need to check its parent VM
        // The action's snapshot should belong to current VM
        if (message)
            *message = tr("Reverting VM...");
        return true;
    }

    return false;
}

qint64 SnapshotsTabPage::snapshotSizeBytes(const QSharedPointer<VM>& snapshot) const
{
    if (!this->m_connection || !this->m_connection->GetCache() || !snapshot)
        return 0;

    qint64 total = 0;

    const QList<QSharedPointer<VBD>> vbds = snapshot->GetVBDs();
    for (const QSharedPointer<VBD>& vbd : vbds)
    {
        if (!vbd)
            continue;

        if (vbd->GetType() != "Disk")
            continue;

        QSharedPointer<VDI> vdi = vbd->GetVDI();
        if (!vdi)
            continue;

        qint64 utilisation = vdi->PhysicalUtilisation();
        if (utilisation <= 0)
            utilisation = vdi->GetData().value("physical_utilization").toLongLong();
        if (utilisation > 0)
            total += utilisation;
    }

    QSharedPointer<VDI> suspendVdi = snapshot->GetSuspendVDI();
    if (suspendVdi)
    {
        qint64 utilisation = suspendVdi->PhysicalUtilisation();
        if (utilisation <= 0)
            utilisation = suspendVdi->GetData().value("physical_utilization").toLongLong();
        if (utilisation > 0)
            total += utilisation;
    }

    return total;
}

QString SnapshotsTabPage::formatSize(qint64 bytes) const
{
    if (bytes <= 0)
        return tr("<None>");

    const double kb = 1024.0;
    const double mb = kb * 1024.0;
    const double gb = mb * 1024.0;
    const double tb = gb * 1024.0;

    if (bytes >= tb)
        return QString("%1 TB").arg(bytes / tb, 0, 'f', 2);
    if (bytes >= gb)
        return QString("%1 GB").arg(bytes / gb, 0, 'f', 2);
    if (bytes >= mb)
        return QString("%1 MB").arg(bytes / mb, 0, 'f', 2);
    if (bytes >= kb)
        return QString("%1 KB").arg(bytes / kb, 0, 'f', 2);
    return QString("%1 B").arg(bytes);
}

QPixmap SnapshotsTabPage::noScreenshotPixmap() const
{
    const int width = 100;
    const int height = 75;
    QPixmap pixmap(width, height);
    pixmap.fill(Qt::black);

    QPainter painter(&pixmap);
    painter.setPen(Qt::white);
    painter.drawText(pixmap.rect(), Qt::AlignCenter, tr("No screenshot"));
    return pixmap;
}

SnapshotsTabPage::SnapshotsView SnapshotsTabPage::currentViewMode() const
{
    return this->ui->viewStack->currentIndex() == 0 ? SnapshotsView::TreeView : SnapshotsView::ListView;
}

void SnapshotsTabPage::setViewMode(SnapshotsView view)
{
    if (view == SnapshotsView::TreeView)
    {
        this->ui->viewStack->setCurrentIndex(0);
        this->ui->snapshotTree->SetTreeMode(true);
        if (this->m_treeViewAction)
            this->m_treeViewAction->setChecked(true);
    }
    else
    {
        this->ui->viewStack->setCurrentIndex(1);
        if (this->m_listViewAction)
            this->m_listViewAction->setChecked(true);
    }

    if (!this->m_object.isNull())
        this->s_viewByVmRef[this->m_object->OpaqueRef()] = view;

    this->updateButtonStates();
}

QString SnapshotsTabPage::selectedSnapshotRef(QString* snapshotName) const
{
    if (this->ui->viewStack->currentIndex() == 0)
    {
        if (ui->snapshotTree->selectedItems().isEmpty())
            return QString();

        auto* icon = dynamic_cast<SnapshotIcon*>(ui->snapshotTree->selectedItems().first());
        if (!icon || !icon->IsSelectable())
            return QString();

        if (snapshotName)
            *snapshotName = icon->text();

        return icon->data(Qt::UserRole).toString();
    }

    QList<QTableWidgetItem*> selection = this->ui->snapshotTable->selectedItems();
    if (selection.isEmpty())
        return QString();

    QTableWidgetItem* item = selection.first();
    if (snapshotName)
        *snapshotName = this->ui->snapshotTable->item(item->row(), 1)->text();

    return item->data(Qt::UserRole).toString();
}

void SnapshotsTabPage::onSnapshotContextMenu(const QPoint& pos)
{
    if (!this->m_vm)
        return;

    const bool treeView = this->ui->viewStack->currentIndex() == 0;
    QString snapshotRef;
    if (treeView)
    {
        QListWidgetItem* item = this->ui->snapshotTree->itemAt(pos);
        auto* icon = dynamic_cast<SnapshotIcon*>(item);
        if (icon && icon->IsSelectable())
        {
            if (!item->isSelected())
            {
                this->ui->snapshotTree->setCurrentItem(item);
            }
            snapshotRef = icon->data(Qt::UserRole).toString();
        }
    } else
    {
        QTableWidgetItem* item = this->ui->snapshotTable->itemAt(pos);
        if (item)
        {
            if (!item->isSelected())
            {
                this->ui->snapshotTable->selectRow(item->row());
            }
            snapshotRef = item->data(Qt::UserRole).toString();
        }
    }
    QSharedPointer<VM> snapshot = this->m_vm->GetCache()->ResolveObject<VM>(XenObjectType::VM, snapshotRef);

    QMenu menu(this);
    QAction* takeSnapshotAction = menu.addAction(tr("Take Snapshot..."));
    QAction* revertAction = menu.addAction(tr("Revert to Snapshot..."));
    QMenu* saveMenu = menu.addMenu(tr("Save"));
    QAction* saveVmAction = saveMenu->addAction(tr("New VM from Snapshot..."));
    QAction* saveTemplateAction = saveMenu->addAction(tr("New Template from Snapshot..."));
    QAction* exportAction = saveMenu->addAction(tr("Export Snapshot as Template..."));
    menu.addSeparator();

    QMenu* viewMenu = menu.addMenu(tr("View"));
    viewMenu->addAction(this->m_treeViewAction);
    viewMenu->addAction(this->m_listViewAction);
    viewMenu->addSeparator();
    viewMenu->addAction(this->m_scheduledSnapshotsAction);

    if (!treeView)
    {
        QMenu* sortMenu = menu.addMenu(tr("Sort By"));
        sortMenu->addAction(this->m_sortByTypeAction);
        sortMenu->addAction(this->m_sortByNameAction);
        sortMenu->addAction(this->m_sortByCreatedAction);
        sortMenu->addAction(this->m_sortBySizeAction);
    }

    menu.addSeparator();
    QAction* deleteAction = menu.addAction(tr("Delete Snapshot"));
    QAction* propertiesAction = menu.addAction(tr("Properties..."));

    bool canRevert = false;
    bool canDelete = false;
    bool canSave = false;
    bool canProperties = false;
    bool canTake = false;

    MainWindow* mainWindow = qobject_cast<MainWindow*>(this->window());
    if (mainWindow && !snapshotRef.isEmpty())
    {
        RevertToSnapshotCommand revertCmd(snapshotRef, mainWindow);
        DeleteSnapshotCommand deleteCmd(snapshotRef, mainWindow);
        NewVMFromSnapshotCommand newVmCmd(snapshotRef, this->m_connection, mainWindow);
        NewTemplateFromSnapshotCommand newTemplateCmd(snapshotRef, this->m_connection, mainWindow);
        ExportSnapshotAsTemplateCommand exportCmd(snapshotRef, this->m_connection, mainWindow);

        canRevert = revertCmd.CanRun();
        canDelete = deleteCmd.CanRun();
        canSave = newVmCmd.CanRun() || newTemplateCmd.CanRun() || exportCmd.CanRun();
        canProperties = true;

        // C# SetContextMenuMultiSelection: only Delete works on several snapshots
        const QStringList selectedRefs = this->selectedSnapshotRefs();
        if (selectedRefs.size() > 1)
        {
            canRevert = canSave = canProperties = false;
            canDelete = this->canDeleteSnapshots(selectedRefs);
        }
    }

    if (mainWindow)
    {
        TakeSnapshotCommand takeCmd(this->m_vm, mainWindow);
        canTake = takeCmd.CanRun();
    }

    takeSnapshotAction->setEnabled(canTake);
    revertAction->setEnabled(canRevert);
    saveMenu->setEnabled(canSave);
    deleteAction->setEnabled(canDelete);
    propertiesAction->setEnabled(canProperties);

    QWidget* menuAnchor = treeView
        ? static_cast<QWidget*>(this->ui->snapshotTree)
        : static_cast<QWidget*>(this->ui->snapshotTable);
    QAction* selectedAction = menu.exec(menuAnchor->mapToGlobal(pos));

    if (selectedAction == takeSnapshotAction)
    {
        this->onTakeSnapshot();
    }
    else if (selectedAction == revertAction)
    {
        // The clicked one: the selection may have changed while the menu was open
        this->revertToSnapshot(snapshotRef);
    }
    else if (selectedAction == saveVmAction)
    {
        QWidget* window = this->window();
        MainWindow* mainWindow = window ? qobject_cast<MainWindow*>(window) : nullptr;
        if (mainWindow)
        {
            NewVMFromSnapshotCommand cmd(snapshotRef, this->m_connection, mainWindow);
            cmd.Run();
        }
    }
    else if (selectedAction == saveTemplateAction)
    {
        QWidget* window = this->window();
        MainWindow* mainWindow = window ? qobject_cast<MainWindow*>(window) : nullptr;
        if (mainWindow)
        {
            NewTemplateFromSnapshotCommand cmd(snapshotRef, this->m_connection, mainWindow);
            cmd.Run();
        }
    }
    else if (selectedAction == exportAction)
    {
        QWidget* window = this->window();
        MainWindow* mainWindow = window ? qobject_cast<MainWindow*>(window) : nullptr;
        if (mainWindow)
        {
            ExportSnapshotAsTemplateCommand cmd(snapshotRef, this->m_connection, mainWindow);
            cmd.Run();
        }
    }
    else if (selectedAction == deleteAction)
    {
        this->onDeleteSnapshot();
    }
    else if (selectedAction == propertiesAction)
    {
        if (!snapshotRef.isEmpty() && this->m_connection)
        {
            SnapshotPropertiesDialog dialog(snapshot, this->window());
            dialog.exec();
        }
    }
}

void SnapshotsTabPage::onScheduledSnapshotsToggled()
{
    if (!this->m_scheduledSnapshotsAction)
        return;

    this->m_showScheduledSnapshots = this->m_scheduledSnapshotsAction->isChecked();
    this->populateSnapshotTree();
    this->updateButtonStates();
}

void SnapshotsTabPage::onVmssLinkClicked()
{
    // C# runs VMGroupCommand<VMSS> for the VM: the pool's VM Snapshot Schedules dialog
    if (!this->m_vm)
        return;
    ManageVMGroupsCommand command(VMGroup::Kind::VMSS, MainWindow::instance());
    command.SetSelectionOverride({this->m_vm});
    if (command.CanRun())
        command.Run();
}

bool SnapshotsTabPage::isScheduledSnapshot(const QSharedPointer<VM>& snapshot) const
{
    return snapshot && (snapshot->IsSnapshotFromVMPP() || snapshot->IsVMSSSnapshot());
}

bool SnapshotsTabPage::shouldShowSnapshot(const QSharedPointer<VM>& snapshot) const
{
    return this->m_showScheduledSnapshots || !this->isScheduledSnapshot(snapshot);
}

void SnapshotsTabPage::addCurrentStateIcon(SnapshotIcon* parentIcon)
{
    this->ui->snapshotTree->AddSnapshot(new SnapshotIcon(tr("Now"), QString(), parentIcon, this->ui->snapshotTree, SnapshotIcon::VMImageIndex));
}

void SnapshotsTabPage::buildSnapshotTree(const QString& snapshotRef,
                                         SnapshotIcon* parentIcon,
                                         const QHash<QString, QSharedPointer<VM>>& snapshots,
                                         const QMultiHash<QString, QString>& childrenByParent)
{
    const QSharedPointer<VM> snapshot = snapshots.value(snapshotRef);
    if (!snapshot)
        return;
    const bool showSnapshot = this->shouldShowSnapshot(snapshot);
    SnapshotIcon* currentIcon = parentIcon;

    if (showSnapshot)
    {
        const QString powerState = snapshot->GetPowerState();
        const bool isSuspended = powerState == "Suspended";
        const bool isScheduled = this->isScheduledSnapshot(snapshot);
        const int iconIndex = isScheduled
            ? (isSuspended ? SnapshotIcon::ScheduledDiskMemorySnapshot : SnapshotIcon::ScheduledDiskSnapshot)
            : (isSuspended ? SnapshotIcon::DiskAndMemorySnapshot : SnapshotIcon::DiskSnapshot);

        QString labelTime;
        const QDateTime snapshotTime = snapshot->SnapshotTime();
        if (snapshotTime.isValid())
        {
            QDateTime dt = snapshotTime.toLocalTime().addSecs(this->m_connection->GetServerTimeOffsetSeconds());
            labelTime = dt.toString("yyyy-MM-dd HH:mm:ss");
        }
        else
        {
            const QString timestamp = snapshot->GetData().value("snapshot_time").toString();
            if (!timestamp.isEmpty())
                labelTime = timestamp;
        }

        QString labelName = snapshot->GetName();
        if (labelName.isEmpty())
            labelName = tr("Unnamed Snapshot");

        SnapshotIcon* snapshotIcon = new SnapshotIcon(labelName, labelTime, parentIcon, this->ui->snapshotTree, iconIndex);
        snapshotIcon->setData(Qt::UserRole, snapshotRef);
        this->ui->snapshotTree->AddSnapshot(snapshotIcon);
        currentIcon = snapshotIcon;
    }

    if (this->m_vm->ParentRef() == snapshotRef)
        this->addCurrentStateIcon(currentIcon);

    const QList<QString> children = childrenByParent.values(snapshotRef);
    for (const QString& childRef : children)
        this->buildSnapshotTree(childRef, currentIcon, snapshots, childrenByParent);
}

void SnapshotsTabPage::refreshVmssPanel()
{
    // C# Reference: SnapshotsPage.RefreshVMSSPanel() and the VM setter
    if (!this->m_connection || !this->m_vm)
    {
        if (this->m_scheduledSnapshotsAction)
            this->m_scheduledSnapshotsAction->setVisible(false);
        this->ui->vmssPanel->setVisible(false);
        return;
    }

    // TODO: verify XCP-ng hosts report "restrict_vmss" in license_params. RestrictVMSnapshotSchedule()
    // treats a missing key as restricted (C# BoolKeyPreferTrue), which would hide the scheduled
    // snapshots toggle and always report "not in a snapshot schedule".
    const bool vmssForbidden = GpuHelpers::FeatureForbidden(this->m_connection, &Host::RestrictVMSnapshotSchedule);

    if (this->m_scheduledSnapshotsAction)
        this->m_scheduledSnapshotsAction->setVisible(!vmssForbidden);

    // C# Reference: Helpers.FalconOrGreater(connection) - true when the coordinator is unknown
    bool falconOrGreater = true;
    XenCache* cache = this->m_connection->GetCache();
    QSharedPointer<Pool> pool = cache ? cache->GetPoolOfOne() : QSharedPointer<Pool>();
    QSharedPointer<Host> coordinator = pool ? pool->GetMasterHost() : QSharedPointer<Host>();
    if (coordinator && coordinator->IsValid())
    {
        const QString platformVersion = coordinator->PlatformVersion();
        falconOrGreater = !platformVersion.isEmpty() && Misc::ProductVersionCompare(platformVersion, QStringLiteral("2.2.50")) >= 0;
    }

    if (!falconOrGreater)
    {
        this->ui->vmssPanel->setVisible(false);
        return;
    }

    this->ui->vmssPanel->setVisible(true);

    const QString vmssRef = this->m_vm->SnapshotScheduleRef();
    QSharedPointer<VMSS> vmss = (cache && !vmssRef.isEmpty() && vmssRef != XENOBJECT_NULL)
        ? cache->ResolveObject<VMSS>(vmssRef)
        : QSharedPointer<VMSS>();

    if (!vmss || !vmss->IsValid() || vmssForbidden)
    {
        this->ui->vmssInfoLabel->setText(tr("This VM is not currently part of a snapshot schedule"));
        this->ui->vmssInfoIconLabel->setPixmap(QPixmap(":/icons/info3_16.png"));
        const QString linkText = vmssForbidden ? tr("Tell me more ...") : tr("View snapshot schedules");
        this->ui->vmssLinkLabel->setText(QStringLiteral("<a href=\"#\">%1</a>").arg(linkText.toHtmlEscaped()));
    } else
    {
        this->ui->vmssInfoLabel->setText(tr("This VM is currently part of the snapshot schedule '%1'").arg(vmss->GetName()));
        this->ui->vmssInfoIconLabel->setPixmap(QPixmap(":/icons/tick_h32bit_16.png"));
        this->ui->vmssLinkLabel->setText(QStringLiteral("<a href=\"#\">%1</a>").arg(tr("View snapshot schedules").toHtmlEscaped()));
    }
}
