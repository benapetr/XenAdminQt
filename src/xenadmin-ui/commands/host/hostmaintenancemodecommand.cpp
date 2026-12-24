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

#include "hostmaintenancemodecommand.h"
#include "hostntolprompt.h"
#include "../../dialogs/evacuatehostdialog.h"
#include "../../dialogs/exitmaintenancemodedialog.h"
#include "../../dialogs/roleelevationdialog.h"
#include "../../mainwindow.h"
#include "xenlib/xencache.h"
#include "xenlib/xen/role.h"
#include "xenlib/xen/vm.h"
#include "xenlib/xen/network/connection.h"
#include "xenlib/xen/host.h"
#include "xenlib/xen/pool.h"
#include "xenlib/xen/pooljoinrules.h"
#include "xenlib/xen/actions/host/evacuatehostaction.h"
#include "xenlib/xen/actions/host/enablehostaction.h"
#include <QMessageBox>

HostMaintenanceModeCommand::HostMaintenanceModeCommand(MainWindow* mainWindow, QObject* parent)
    : HostCommand(mainWindow, parent),
      m_enterMode(true),
      m_enterModeSpecified(false)
{
}

HostMaintenanceModeCommand::HostMaintenanceModeCommand(MainWindow* mainWindow, bool enterMode, QObject* parent)
    : HostCommand(mainWindow, parent),
      m_enterMode(enterMode),
      m_enterModeSpecified(true)
{
}

HostMaintenanceModeCommand::HostMaintenanceModeCommand(MainWindow* mainWindow, const QStringList& selection, bool enterMode, QObject* parent)
    : HostCommand(mainWindow, parent),
      m_enterMode(enterMode),
      m_enterModeSpecified(true)
{
    Q_UNUSED(selection);
}

HostMaintenanceModeCommand::HostMaintenanceModeCommand(MainWindow* mainWindow, QSharedPointer<Host> host, bool enterMode, QObject* parent)
    : HostCommand(mainWindow, parent),
      m_enterMode(enterMode),
      m_enterModeSpecified(true)
{
    if (!host)
        return;

    QList<QSharedPointer<XenObject>> selection;
    selection.append(host.staticCast<XenObject>());
    this->SetSelectionOverride(selection);
}

bool HostMaintenanceModeCommand::CanRun() const
{
    const QList<QSharedPointer<Host>> hosts = this->getHosts();
    if (hosts.size() != 1)
        return false;

    QSharedPointer<Host> host = hosts.first();
    if (!host || !host->GetConnection())
        return false;

    return PoolJoinRules::GetCoordinator(host->GetConnection()) != nullptr;
}

void HostMaintenanceModeCommand::Run()
{
    if (!this->CanRun())
        return;

    const QSharedPointer<Host> host = this->getSelectedHost();
    if (!host)
        return;

    if (this->m_enterModeSpecified ? this->m_enterMode : host->IsEnabled())
        this->enterMaintenanceMode(host);
    else
        this->exitMaintenanceMode(host);
}

void HostMaintenanceModeCommand::enterMaintenanceMode(const QSharedPointer<Host>& host)
{
    XenConnection* connection = host->GetConnection();
    const QSharedPointer<Pool> pool = host->GetPoolOfOne();
    const bool isOnlyHost = connection->GetCache()->Count(XenObjectType::Host) <= 1;
    const bool isCoordinator = host->IsMaster();

    if (pool && pool->HAEnabled() && isCoordinator)
    {
        QMessageBox::critical(MainWindow::instance(), tr("Enter Maintenance Mode"),
                              tr("Server '%1' cannot be placed in Maintenance Mode because it is the coordinator of an HA-enabled pool.").arg(host->GetName()));
        return;
    }

    // Nothing to decide
    if (!host->HasRunningVMs() && (isOnlyHost || !isCoordinator))
    {
        EvacuateHostAction* action = new EvacuateHostAction(host, QSharedPointer<Host>(),
            HostNtolPrompt::ForOperation(HostNtolPrompt::Operation::EnterMaintenanceMode, host), HostNtolPrompt::ForEnable());
        action->RunAsync(true);
        return;
    }

    // The dialog runs several operations. If the role isn't enough, one login does for all of them.
    AsyncOperation::ElevatedLogin login;
    QList<QSharedPointer<Role>> allowedRoles;
    if (!EvacuateHostDialog::IsOpenFor(host) && !Role::SessionCanPerform(connection, EvacuateHostDialog::RbacMethods(), &allowedRoles))
    {
        RoleElevationDialog dialog(connection, allowedRoles, tr("Enter Maintenance Mode - %1").arg(host->GetName()), MainWindow::instance());
        if (dialog.exec() != QDialog::Accepted)
            return;
        login = dialog.GetLogin();
    }
    EvacuateHostDialog::ShowForHost(host, login, MainWindow::instance());
}

void HostMaintenanceModeCommand::exitMaintenanceMode(const QSharedPointer<Host>& host)
{
    bool restoreVMs = false;
    const QList<QSharedPointer<VM>> vms = ExitMaintenanceModeDialog::VMsToRestore(host);
    if (!vms.isEmpty())
    {
        ExitMaintenanceModeDialog dialog(host, vms, MainWindow::instance());
        if (dialog.exec() != QDialog::Accepted)
            return;
        restoreVMs = dialog.RestoreVMs();
        if (!host->IsConnected())
        {
            QMessageBox::warning(MainWindow::instance(), tr("Exit Maintenance Mode"), tr("You are no longer connected to the server."));
            return;
        }
    }

    EnableHostAction* action = new EnableHostAction(host, restoreVMs, HostNtolPrompt::ForEnable());
    action->RunAsync(true);
}

QString HostMaintenanceModeCommand::MenuText() const
{
    const QSharedPointer<Host> host = this->getSelectedHost();
    const bool enterMode = this->m_enterModeSpecified ? this->m_enterMode : !host || host->IsEnabled();
    return enterMode ? tr("Enter &Maintenance Mode...") : tr("Exit &Maintenance Mode");
}
