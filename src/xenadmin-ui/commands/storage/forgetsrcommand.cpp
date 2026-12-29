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

#include "forgetsrcommand.h"
#include "xenlib/xen/actions/sr/forgetsraction.h"
#include "xenlib/xen/sr.h"
#include "../../mainwindow.h"

ForgetSRCommand::ForgetSRCommand(MainWindow* mainWindow, QObject* parent) : SRCommand(mainWindow, parent)
{
}

bool ForgetSRCommand::CanRun() const
{
    return !this->getSRs([](const SR& sr) { return canRemove(sr, "forget"); }).isEmpty();
}

void ForgetSRCommand::Run()
{
    const QList<QSharedPointer<SR>> srs = this->getSRs([](const SR& sr) { return canRemove(sr, "forget"); });
    if (srs.isEmpty())
        return;

    const bool one = srs.size() == 1;
    if (!this->confirmRemoval(srs,
                              one ? tr("Forget Storage Repository") : tr("Forget Multiple Storage Repositories"),
                              one ? tr("Are you sure you want to forget '%1'?").arg(srs.first()->GetName())
                                  : tr("Are you sure you want to forget these storage repositories?"),
                              one ? tr("Forgetting this storage repository will permanently remove the information used to connect the virtual machines to the virtual disks in the storage repository. The contents of the virtual disks themselves will remain intact.")
                                  : tr("Forgetting these storage repositories will permanently remove the information used to connect the virtual machines to the virtual disks in the storage repositories. The contents of the virtual disks themselves will remain intact."),
                              tr("&Yes, Forget")))
        return;

    QList<AsyncOperation*> actions;
    for (const QSharedPointer<SR>& sr : srs)
    {
        const QString name = sr->GetName();
        ForgetSrAction* action = new ForgetSrAction(sr->GetConnection(), sr->OpaqueRef(), name, nullptr);

        // Show the success in the status bar; failures are shown by OperationManager (also in the history)
        connect(action, &AsyncOperation::completed, MainWindow::instance(), [name]()
        {
            MainWindow::instance()->ShowStatusMessage(tr("Successfully forgotten SR '%1'").arg(name), 5000);
        });
        actions.append(action);
    }

    this->RunMultipleActions(actions, tr("Forgetting SRs"), tr("Forgetting SRs"), tr("SRs forgotten"), true);
}
