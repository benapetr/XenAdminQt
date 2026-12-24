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
#include "xenlib/xen/actions/host/shutdownhostaction.h"
#include <QMessageBox>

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

    // Show warning dialog
    const int count = runnable.count();
    const QString confirmTitle = count == 1 ? "Shutdown Host" : "Shutdown Hosts";
    const QString confirmText = count == 1
        ? QString("Shutting down host '%1' will shut down all VMs running on it.\n\n"
                  "Are you sure you want to continue?")
              .arg(runnable.first()->GetName())
        : "Shutting down these hosts will shut down all VMs running on them.\n\n"
          "Are you sure you want to continue?";

    int ret = QMessageBox::warning(MainWindow::instance(), confirmTitle, confirmText, QMessageBox::Yes | QMessageBox::No);

    if (ret != QMessageBox::Yes)
        return;

    // As in C#, failures are reported in the events list
    QList<AsyncOperation*> actions;
    for (const QSharedPointer<Host>& host : runnable)
        actions.append(new ShutdownHostAction(host, HostNtolPrompt::ForOperation(HostNtolPrompt::Operation::ShutDown, host), nullptr));

    this->RunMultipleActions(actions, QString(), tr("Shutting down servers"), tr("Servers shut down"), true, true);
}

QString ShutdownHostCommand::MenuText() const
{
    return "Shutdown Host";
}

QIcon ShutdownHostCommand::GetIcon() const
{
    return QIcon(":/icons/shutdown.png");
}
