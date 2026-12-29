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

#include "destroysrcommand.h"
#include "../../mainwindow.h"
#include "xenlib/xen/sr.h"
#include "xenlib/xen/actions/sr/destroysraction.h"

DestroySRCommand::DestroySRCommand(MainWindow* mainWindow, QObject* parent) : SRCommand(mainWindow, parent)
{
}

bool DestroySRCommand::CanRun() const
{
    return !this->getSRs([](const SR& sr) { return canRemove(sr, "destroy"); }).isEmpty();
}

void DestroySRCommand::Run()
{
    const QList<QSharedPointer<SR>> srs = this->getSRs([](const SR& sr) { return canRemove(sr, "destroy"); });
    if (srs.isEmpty())
        return;

    const bool one = srs.size() == 1;
    if (!this->confirmRemoval(srs,
                              one ? tr("Destroy Storage Repository") : tr("Destroy Multiple Storage Repositories"),
                              one ? tr("Are you sure you want to destroy '%1'?").arg(srs.first()->GetName())
                                  : tr("Are you sure you want to destroy these storage repositories?"),
                              one ? tr("Destroying this storage repository will permanently remove all associated virtual disks from the underlying storage device.")
                                  : tr("Destroying these storage repositories will permanently remove all associated virtual disks from the underlying storage devices."),
                              tr("&Yes, Destroy")))
        return;

    QList<AsyncOperation*> actions;
    for (const QSharedPointer<SR>& sr : srs)
    {
        const QString name = sr->GetName();
        DestroySrAction* action = new DestroySrAction(sr->GetConnection(), sr->OpaqueRef(), name, nullptr);

        // Show the success in the status bar; failures are shown by OperationManager (also in the history)
        connect(action, &AsyncOperation::completed, MainWindow::instance(), [name]()
        {
            MainWindow::instance()->ShowStatusMessage(tr("Successfully destroyed SR '%1'").arg(name), 5000);
        });
        actions.append(action);
    }

    this->RunMultipleActions(actions, tr("Destroying SRs"), tr("Destroying SRs"), tr("SRs destroyed"), true);
}

QString DestroySRCommand::MenuText() const
{
    return "Destroy Storage Repository";
}
