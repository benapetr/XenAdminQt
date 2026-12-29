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

#include "reverttosnapshotcommand.h"
#include "takesnapshotcommand.h"
#include <QDebug>
#include "../../mainwindow.h"
#include "xenlib/xencache.h"
#include "xenlib/xen/network/connection.h"
#include "xenlib/xen/actions/vm/vmsnapshotcreateaction.h"
#include "xenlib/xen/actions/vm/vmsnapshotrevertaction.h"
#include "xenlib/xen/xenobject.h"
#include "xenlib/xen/vm.h"
#include <QtWidgets>

RevertToSnapshotCommand::RevertToSnapshotCommand(QObject* parent) : Command(nullptr, parent)
{
    // qDebug() << "RevertToSnapshotCommand: Created default constructor";
}

RevertToSnapshotCommand::RevertToSnapshotCommand(MainWindow* mainWindow, QObject* parent) : Command(mainWindow, parent)
{
    // qDebug() << "RevertToSnapshotCommand: Created with MainWindow";
}

RevertToSnapshotCommand::RevertToSnapshotCommand(const QString& snapshotUuid, MainWindow* mainWindow, QObject* parent) : Command(mainWindow, parent), m_snapshotUuid(snapshotUuid)
{
    // qDebug() << "RevertToSnapshotCommand: Created with snapshot UUID:" << snapshotUuid;
}

void RevertToSnapshotCommand::Run()
{
    // qDebug() << "RevertToSnapshotCommand: Executing Revert to Snapshot command";

    if (!this->CanRun())
    {
        qWarning() << "RevertToSnapshotCommand: Cannot execute - snapshot is not valid or cannot be reverted to";
        QMessageBox::warning(nullptr, tr("Cannot Revert to Snapshot"),
                             tr("Cannot revert to the selected snapshot.\n"
                                "Please ensure the snapshot is valid and the VM is not locked."));
        return;
    }

    // The selection may change while a question is open
    const QSharedPointer<VM> snapshot = this->getSnapshot();
    const QSharedPointer<VM> vm = snapshot->SnapshotOf();
    const bool canTakeSnapshot = vm && vm->GetAllowedOperations().contains("snapshot");

    QString message = tr("Are you sure you want to revert to '%1'?").arg(snapshot->GetName());
    const QString created = snapshot->SnapshotTime().toString("yyyy-MM-dd HH:mm:ss");
    if (!created.isEmpty())
        message += "\n" + tr("Created: %1").arg(created);
    message += "\n\n" + tr("Reverting to this snapshot will revert the VM back to the point in time that the snapshot was created, "
                           "and the current state of the VM will be lost.");

    QMessageBox dialog(QMessageBox::Warning, tr("Revert to Snapshot"), message, QMessageBox::Yes | QMessageBox::No, MainWindow::instance());
    dialog.setDefaultButton(QMessageBox::No);
    QCheckBox takeSnapshot(tr("&Take a snapshot of the VM's current state and then revert"));
    if (canTakeSnapshot)
    {
        takeSnapshot.setChecked(true);
        dialog.setCheckBox(&takeSnapshot);
    }
    if (dialog.exec() != QMessageBox::Yes)
        return;

    if (!canTakeSnapshot || !takeSnapshot.isChecked())
    {
        revert(snapshot);
        return;
    }

    TakeSnapshotCommand command(vm, MainWindow::instance());
    if (VMSnapshotCreateAction* action = command.GetCreateSnapshotAction())
    {
        // Only if the current state has really been saved
        connect(action, &AsyncOperation::completed, MainWindow::instance(), [snapshot]() { revert(snapshot); });
        action->RunAsync(true);
    }
}

bool RevertToSnapshotCommand::CanRun() const
{
    if (!MainWindow::instance())
    {
        return false;
    }

    return this->canRevertToSnapshot();
}

QString RevertToSnapshotCommand::MenuText() const
{
    return tr("Revert to Snapshot");
}

bool RevertToSnapshotCommand::canRevertToSnapshot() const
{
    const QString snapshotUuid = this->effectiveSnapshotUuid();
    const QSharedPointer<VM> snapshot = this->getSnapshot();

    if (!snapshot)
    {
        qDebug() << "RevertToSnapshotCommand: Snapshot not found in cache:" << snapshotUuid;
        return false;
    }

    // Verify it's actually a snapshot
    if (!snapshot->IsSnapshot())
    {
        qDebug() << "RevertToSnapshotCommand: Object is not a snapshot:" << snapshotUuid;
        return false;
    }

    // Check if snapshot is being used by any operations
    if (!snapshot->CurrentOperations().isEmpty())
    {
        qDebug() << "RevertToSnapshotCommand: Snapshot has active operations:" << snapshotUuid;
        return false;
    }

    // Check allowed operations
    QStringList allowed_ops = snapshot->GetAllowedOperations();
    if (!allowed_ops.contains("revert"))
    {
        qDebug() << "RevertToSnapshotCommand: Revert operation not allowed for snapshot:" << snapshotUuid;
        return false;
    }

    // Get parent VM and check if it's locked
    QSharedPointer<VM> snapshot_of = snapshot->SnapshotOf();
    if (!snapshot_of.isNull())
    {
        QVariantMap vmCurrentOps = snapshot_of->CurrentOperations();
        // Allow revert if VM has no critical operations
        // (Some operations like snapshot creation are allowed during revert)
        for (const QVariant& op : vmCurrentOps)
        {
            QString operation = op.toString();
            if (operation == "changing_VCPUs" ||
                operation == "changing_memory" ||
                operation == "migrating" ||
                operation == "pool_migrate")
            {
                qDebug() << "RevertToSnapshotCommand: Parent VM has critical operation:" << operation;
                return false;
            }
        }
    }

    return true;
}

QSharedPointer<VM> RevertToSnapshotCommand::getSnapshot() const
{
    const QString snapshotUuid = this->effectiveSnapshotUuid();
    const QSharedPointer<XenObject> selectedObject = this->GetObject();
    if (snapshotUuid.isEmpty() || !selectedObject || !selectedObject->GetCache())
        return QSharedPointer<VM>();
    return selectedObject->GetCache()->ResolveObject<VM>(XenObjectType::VM, snapshotUuid);
}

void RevertToSnapshotCommand::revert(QSharedPointer<VM> snapshot)
{
    XenConnection* connection = snapshot->GetConnection();
    if (!connection || !connection->IsConnected())
    {
        qWarning() << "RevertToSnapshotCommand: Not connected";
        QMessageBox::critical(MainWindow::instance(), tr("Revert Error"), tr("Not connected to XenServer."));
        return;
    }

    if (!snapshot->IsValid())
    {
        qWarning() << "RevertToSnapshotCommand: The snapshot is gone:" << snapshot->OpaqueRef();
        QMessageBox::critical(MainWindow::instance(), tr("Revert Error"), tr("The snapshot no longer exists."));
        return;
    }

    // Create VMSnapshotRevertAction (matches C# VMSnapshotRevertAction pattern)
    // Action handles VM power cycle tracking and is cancellable
    VMSnapshotRevertAction* action = new VMSnapshotRevertAction(snapshot, MainWindow::instance());

    // Run action asynchronously (matches C# pattern - no modal dialog)
    // Progress shown in status bar via OperationManager signals
    action->RunAsync(true);
}

QString RevertToSnapshotCommand::effectiveSnapshotUuid() const
{
    if (!this->m_snapshotUuid.isEmpty())
        return this->m_snapshotUuid;

    if (this->getSelectedObjectType() != XenObjectType::VM)
        return QString();

    return this->getSelectedObjectRef();
}
