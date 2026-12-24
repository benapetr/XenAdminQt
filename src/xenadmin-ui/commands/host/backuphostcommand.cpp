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

#include "backuphostcommand.h"
#include "../../mainwindow.h"
#include "xenlib/xen/actions/host/hostbackuprestoreaction.h"
#include "xenlib/xen/host.h"
#include <QFileDialog>

BackupHostCommand::BackupHostCommand(MainWindow* mainWindow, QObject* parent) : HostCommand(mainWindow, parent)
{
}

QString BackupHostCommand::MenuText() const
{
    return tr("&Back Up...");
}

bool BackupHostCommand::CanRun() const
{
    const QList<QSharedPointer<Host>> hosts = this->getHosts();
    return hosts.size() == 1 && this->getSelectedObjects().size() == 1 && hosts.first() && hosts.first()->IsLive();
}

void BackupHostCommand::Run()
{
    if (!this->CanRun())
        return;

    const QSharedPointer<Host> host = this->getHosts().first();
    QFileDialog dialog(MainWindow::instance(), tr("Back Up Server '%1'").arg(host->GetName()));
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setNameFilters({tr("Server Backup Files (*.xbk)"), tr("All Files (*)")});
    dialog.setDefaultSuffix("xbk");
    if (dialog.exec() != QDialog::Accepted || dialog.selectedFiles().isEmpty() || !host->IsValid())
        return;

    HostBackupRestoreAction* action = new HostBackupRestoreAction(host, HostBackupRestoreAction::Type::Backup, dialog.selectedFiles().first());
    action->RunAsync(true);
}
