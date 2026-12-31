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

#include "drcommands.h"
#include "../../mainwindow.h"
#include "../../dialogs/drconfiguredialog.h"
#include "../../dialogs/drfailoverwizard.h"
#include "xenlib/xen/actions/delegatedasyncoperation.h"
#include "xenlib/xen/network/connection.h"
#include "xenlib/xen/pool.h"
#include "xenlib/xen/sr.h"
#include "xenlib/xen/xenapi/xenapi_SR.h"
#include "xenlib/xencache.h"

DRCommand::DRCommand(MainWindow* mainWindow, QObject* parent) : PoolCommand(mainWindow, parent)
{
}

QSharedPointer<Pool> DRCommand::getTargetPool() const
{
    XenConnection* connection = nullptr;
    for (const QSharedPointer<XenObject>& object : this->getSelectedObjects())
    {
        if (!object || !object->GetConnection() || (connection && object->GetConnection() != connection))
            return QSharedPointer<Pool>();
        connection = object->GetConnection();
    }
    return connection && connection->IsConnected() ? connection->GetCache()->GetPoolOfOne() : QSharedPointer<Pool>();
}

bool DRCommand::CanRun() const
{
    return !this->getTargetPool().isNull();
}

DRConfigureCommand::DRConfigureCommand(MainWindow* mainWindow, QObject* parent) : DRCommand(mainWindow, parent)
{
}

QString DRConfigureCommand::MenuText() const
{
    return tr("&Configure...");
}

void DRConfigureCommand::Run()
{
    const QSharedPointer<Pool> pool = this->getTargetPool();
    if (!pool)
        return;

    const QPointer<XenConnection> connection = pool->GetConnection();
    DRConfigureDialog dialog(pool, MainWindow::instance());
    if (dialog.exec() != QDialog::Accepted || !connection)
        return;

    QList<AsyncOperation*> actions;
    const auto add = [&](const QStringList& refs, bool enable)
    {
        for (const QString& ref : refs)
        {
            const QSharedPointer<SR> sr = connection->GetCache()->ResolveObject<SR>(ref);
            auto* action = new DelegatedAsyncOperation(connection,
                (enable ? tr("Enabling pool metadata replication on storage '%1'") : tr("Disabling pool metadata replication on storage '%1'")).arg(sr ? sr->GetName() : ref),
                enable ? tr("Enabling pool metadata replication") : tr("Disabling pool metadata replication"),
                [ref, enable](DelegatedAsyncOperation* self)
                {
                    if (enable)
                        XenAPI::SR::enable_database_replication(self->GetSession(), ref);
                    else
                        XenAPI::SR::disable_database_replication(self->GetSession(), ref);
                    self->SetDescription(enable ? tr("Pool metadata replication enabled") : tr("Pool metadata replication disabled"));
                });
            action->AddApiMethodToRoleCheck(enable ? "SR.enable_database_replication" : "SR.disable_database_replication");
            actions.append(action);
        }
    };
    add(dialog.GetSrsToDisable(), false);
    add(dialog.GetSrsToEnable(), true);
    if (!actions.isEmpty())
        this->RunMultipleActions(actions, tr("Configuring DR"), QString(), QString(), true);
}

DisasterRecoveryCommand::DisasterRecoveryCommand(MainWindow* mainWindow, QObject* parent) : DRCommand(mainWindow, parent)
{
}

QString DisasterRecoveryCommand::MenuText() const
{
    return tr("&Disaster Recovery Wizard...");
}

void DisasterRecoveryCommand::Run()
{
    DrFailoverWizard::ShowFor(this->getTargetPool(), MainWindow::instance());
}
