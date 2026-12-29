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

#include "shutdownhostcommand.h"
#include "hostntolprompt.h"
#include "../../mainwindow.h"
#include "xenlib/xen/host.h"
#include "xenlib/xen/pool.h"
#include "xenlib/xen/vm.h"
#include "xenlib/xencache.h"
#include "xenlib/xen/actions/host/shutdownhostaction.h"
#include <QMessageBox>
#include <QPushButton>

ShutdownHostCommand::ShutdownHostCommand(MainWindow* mainWindow, QObject* parent) : HostCommand(mainWindow, parent)
{
}

namespace
{
    bool canShutdownHost(const QSharedPointer<Host>& host)
    {
        if (!host)
            return false;

        if (!host->IsLive())
            return false;

        return host->CurrentOperations().isEmpty();
    }
}

bool ShutdownHostCommand::CanRun() const
{
    const QList<QSharedPointer<Host>> hosts = this->getHosts();
    if (hosts.isEmpty())
        return false;

    for (const QSharedPointer<Host>& host : hosts)
    {
        if (canShutdownHost(host))
            return true;
    }

    return false;
}

void ShutdownHostCommand::Run()
{
    QList<QSharedPointer<Host>> runnable;
    const QList<QSharedPointer<Host>> hosts = this->getHosts();
    for (const QSharedPointer<Host>& host : hosts)
    {
        if (canShutdownHost(host))
            runnable.append(host);
    }

    if (runnable.isEmpty())
        return;

    // C# ShutDownHostCommand.ConfirmationDialogText
    bool hasRunningVMs = false;
    QStringList hciHosts, coordinators;
    for (const QSharedPointer<Host>& host : runnable)
    {
        if (host->HasRunningVMs())
            hasRunningVMs = true;

        for (const QSharedPointer<VM>& vm : host->GetResidentVMs())
        {
            if (vm && vm->HciWarnBeforeShutdown())
            {
                hciHosts.append(host->GetName());
                break;
            }
        }

        if (host->IsMaster() && host->GetCache()->Count(XenObjectType::Host) > 1)
            coordinators.append(host->GetName());
    }

    const int count = runnable.count();
    QString confirmText;
    if (!hciHosts.isEmpty())
    {
        confirmText = hciHosts.count() == 1
            ? tr("Shutting down a server will also shut down all the VMs running on it. '%1' is running a storage "
                 "virtual appliance and shutting it down might impact the availability of your storage. "
                 "Are you sure you want to continue?").arg(hciHosts.first())
            : tr("Shutting down a server will also shut down all the VMs running on it. The following servers are "
                 "running a storage virtual appliance and shutting them down might impact the availability of your "
                 "storage:\n\n%1\n\nAre you sure you want to continue?").arg(hciHosts.join("\n"));
    } else if (hasRunningVMs)
    {
        confirmText = count == 1
            ? tr("Are you sure you want to shut down '%1'?\n\nThis will also shut down all the VMs currently running on it.")
                  .arg(runnable.first()->GetName())
            : tr("Are you sure you want to shut down the selected servers?\n\nThis will also shut down all the VMs currently running on them.");
    } else
    {
        confirmText = count == 1
            ? tr("Are you sure you want to shut down '%1'?").arg(runnable.first()->GetName())
            : tr("Are you sure you want to shut down the selected servers?");
    }

    if (!coordinators.isEmpty())
    {
        confirmText += "\n\n";
        confirmText += coordinators.count() == 1
            ? tr("%1 is the pool coordinator. It is strongly recommended to nominate a new coordinator for the pool "
                 "before proceeding.").arg(coordinators.first())
            : tr("%1 are pool coordinators. It is strongly recommended to nominate a new coordinator for each affected "
                 "pool before proceeding.").arg(coordinators.join(", "));
    }

    QMessageBox msgBox(MainWindow::instance());
    msgBox.setWindowTitle(count == 1 ? tr("Shut Down Server") : tr("Shut Down Multiple Servers"));
    msgBox.setText(confirmText);
    msgBox.setIcon(QMessageBox::Warning);
    QPushButton* yesButton = msgBox.addButton(tr("&Yes, Shut Down"), QMessageBox::YesRole);
    QPushButton* noButton = msgBox.addButton(QMessageBox::No);
    msgBox.setDefaultButton(noButton);
    msgBox.exec();
    if (msgBox.clickedButton() != yesButton)
        return;

    // As in C#, failures are reported in the events list
    QList<AsyncOperation*> actions;
    for (const QSharedPointer<Host>& host : runnable)
        actions.append(new ShutdownHostAction(host, HostNtolPrompt::ForOperation(HostNtolPrompt::Operation::ShutDown, host), nullptr));

    this->RunMultipleActions(actions, QString(), tr("Shutting down servers"), tr("Servers shut down"), true);
}

QString ShutdownHostCommand::MenuText() const
{
    return "Shutdown Host";
}

QIcon ShutdownHostCommand::GetIcon() const
{
    return QIcon(":/icons/shutdown.png");
}
