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

#include <QMessageBox>
#include "trimsrcommand.h"
#include "../../mainwindow.h"
#include "xenlib/xen/sr.h"
#include "xenlib/xen/actions/sr/srtrimaction.h"

TrimSRCommand::TrimSRCommand(MainWindow* mainWindow, QObject* parent) : SRCommand(mainWindow, parent)
{
}

static bool canTrim(const SR& sr)
{
    return sr.SupportsTrim() && !sr.GetFirstAttachedStorageHost().isNull();
}

bool TrimSRCommand::CanRun() const
{
    return !this->getSRs(canTrim).isEmpty();
}

void TrimSRCommand::Run()
{
    const QList<QSharedPointer<SR>> srs = this->getSRs(canTrim);
    if (srs.isEmpty())
        return;

    QStringList names;
    for (const QSharedPointer<SR>& sr : srs)
        names << sr->GetName();

    QMessageBox msgBox(QMessageBox::Question, tr("Reclaim Freed Space"),
                       tr("Do you want to reclaim the freed space of:\n\n%1").arg(names.join("\n")),
                       QMessageBox::Yes | QMessageBox::No, MainWindow::instance());
    msgBox.setTextFormat(Qt::PlainText);
    msgBox.setInformativeText(tr("This may place significant load on the storage controller, temporarily affecting the storage's performance."));
    msgBox.setDefaultButton(QMessageBox::Yes);
    if (msgBox.exec() != QMessageBox::Yes)
        return;

    QList<AsyncOperation*> actions;
    for (const QSharedPointer<SR>& sr : srs)
    {
        const QString name = sr->GetName();
        SrTrimAction* action = new SrTrimAction(sr->GetConnection(), sr, nullptr);

        // Show the success in the status bar; failures are shown by OperationManager (also in the history)
        connect(action, &AsyncOperation::completed, MainWindow::instance(), [name]()
        {
            MainWindow::instance()->ShowStatusMessage(tr("Successfully trimmed SR '%1'").arg(name), 5000);
        });
        actions.append(action);
    }

    this->RunMultipleActions(actions, tr("Reclaiming freed space"), tr("Reclaiming freed space"), tr("Completed"), true);
}

QString TrimSRCommand::MenuText() const
{
    return "Trim SR...";
}
