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

#include "restorehostfrombackupcommand.h"
#include "../../mainwindow.h"
#include "xenlib/xen/actions/host/hostbackuprestoreaction.h"
#include "xenlib/xen/host.h"
#include <QFileDialog>
#include <QMessageBox>

RestoreHostFromBackupCommand::RestoreHostFromBackupCommand(MainWindow* mainWindow, QObject* parent) : HostCommand(mainWindow, parent)
{
}

QString RestoreHostFromBackupCommand::MenuText() const
{
    return tr("Restore From Back&up...");
}

bool RestoreHostFromBackupCommand::CanRun() const
{
    const QList<QSharedPointer<Host>> hosts = this->getHosts();
    return hosts.size() == 1 && this->getSelectedObjects().size() == 1 && hosts.first() && hosts.first()->IsLive();
}

void RestoreHostFromBackupCommand::Run()
{
    if (!this->CanRun())
        return;

    const QSharedPointer<Host> host = this->getHosts().first();
    const QString name = host->GetName();
    QFileDialog dialog(MainWindow::instance(), tr("Restore Server '%1' From Backup").arg(name));
    dialog.setFileMode(QFileDialog::ExistingFile);
    dialog.setNameFilters({tr("Server Backup Files (*.xbk)"), tr("All Files (*)")});
    if (dialog.exec() != QDialog::Accepted || dialog.selectedFiles().isEmpty() || !host->IsValid())
        return;

    HostBackupRestoreAction* action = new HostBackupRestoreAction(host, HostBackupRestoreAction::Type::Restore, dialog.selectedFiles().first());
    connect(action, &AsyncOperation::completed, MainWindow::instance(), [name]()
    {
        // The server only has the file now, what is on it is not used yet
        QMessageBox* box = new QMessageBox(QMessageBox::Information, tr("Restore From Backup"),
                                           tr("Backup file loaded to server '%1'. Refer to the documentation of your server for instructions on how to "
                                              "complete the restore procedure.").arg(name), QMessageBox::Ok, MainWindow::instance());
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->open();
    });
    action->RunAsync(true);
}
