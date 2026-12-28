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

#include "disablechangedblocktrackingcommand.h"
#include "xenlib/xen/actions/vdi/vdidisablecbtaction.h"
#include "xenlib/xen/network/connection.h"
#include "xenlib/xencache.h"
#include "xenlib/operations/parallelaction.h"
#include "xenlib/xen/vm.h"
#include "xenlib/xen/vbd.h"
#include "xenlib/xen/vdi.h"
#include "../../mainwindow.h"
#include <QMessageBox>
#include <QSet>

DisableChangedBlockTrackingCommand::DisableChangedBlockTrackingCommand(MainWindow* mainWindow, QObject* parent) : VMCommand(mainWindow, parent)
{
}

bool DisableChangedBlockTrackingCommand::CanRun() const
{
    if (!this->isCbtLicensed(QString()))
        return false;

    const QList<QSharedPointer<VM>> vms = this->getVMs();
    for (const QSharedPointer<VM>& vm : vms)
    {
        if (vm->GetConnection() != vms.first()->GetConnection())
            return false;
    }

    // At least one of the VMs must have such a disk
    return !this->disksWithCbt().isEmpty();
}

void DisableChangedBlockTrackingCommand::Run()
{
    const QList<QSharedPointer<VM>> vms = this->getVMs();
    if (vms.isEmpty())
        return;

    const QString message = vms.size() == 1
        ? tr("Are you sure you want to disable Changed Block Tracking for VM '%1'?\n\n"
             "This will prevent incremental backups from working until CBT is re-enabled.").arg(vms.first()->GetName())
        : tr("Are you sure you want to disable Changed Block Tracking for the selected VMs?\n\n"
             "This will prevent incremental backups from working until CBT is re-enabled.");

    QMessageBox::StandardButton reply = QMessageBox::question(
        MainWindow::instance(),
        tr("Disable Changed Block Tracking"),
        message,
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);

    if (reply != QMessageBox::Yes)
        return;

    XenConnection* conn = vms.first()->GetConnection();
    if (!conn || !conn->IsConnected())
    {
        QMessageBox::warning(MainWindow::instance(), tr("Not Connected"), tr("Not connected to XenServer"));
        return;
    }

    QList<AsyncOperation*> actions;
    const QList<QPair<QSharedPointer<VM>, QSharedPointer<VDI>>> disks = this->disksWithCbt();
    for (const auto& disk : disks)
        actions.append(new VDIDisableCbtAction(conn, disk.first->GetName(), disk.second->OpaqueRef(), nullptr));

    if (actions.isEmpty())
    {
        QMessageBox::information(MainWindow::instance(), tr("No CBT Enabled"), tr("The selected VM does not have Changed Block Tracking enabled."));
        return;
    }

    if (actions.count() == 1)
    {
        actions.first()->RunAsync(true);
    } else
    {
        ParallelAction* parallelOp = new ParallelAction(
            tr("Disable Changed Block Tracking"),
            tr("Disabling Changed Block Tracking for selected VMs"),
            tr("Disabled Changed Block Tracking for selected VMs"),
            actions,
            conn);
        parallelOp->RunAsync(true);
    }
}

QString DisableChangedBlockTrackingCommand::MenuText() const
{
    return tr("Disable Changed Block &Tracking");
}

bool DisableChangedBlockTrackingCommand::isCbtLicensed(const QString& connRef) const
{
    // TODO: Check Host.RestrictChangedBlockTracking restriction
    // For now, assume CBT is licensed
    // In C#: Helpers.FeatureForbidden(vm.Connection, Host.RestrictChangedBlockTracking)
    Q_UNUSED(connRef);
    return true;
}

QList<QPair<QSharedPointer<VM>, QSharedPointer<VDI>>> DisableChangedBlockTrackingCommand::disksWithCbt() const
{
    QList<QPair<QSharedPointer<VM>, QSharedPointer<VDI>>> disks;
    QSet<QString> found; // VMs may share a disk
    const QList<QSharedPointer<VM>> vms = this->getVMs();
    for (const QSharedPointer<VM>& vm : vms)
    {
        if (vm->IsTemplate())
            continue;

        const QList<QSharedPointer<VBD>> vbds = vm->GetVBDs();
        for (const QSharedPointer<VBD>& vbd : vbds)
        {
            const QSharedPointer<VDI> vdi = vbd ? vbd->GetVDI() : QSharedPointer<VDI>();
            if (!vdi || !vdi->IsValid() || !vdi->IsCBTEnabled() || found.contains(vdi->OpaqueRef()))
                continue;
            found.insert(vdi->OpaqueRef());
            disks.append(qMakePair(vm, vdi));
        }
    }
    return disks;
}
