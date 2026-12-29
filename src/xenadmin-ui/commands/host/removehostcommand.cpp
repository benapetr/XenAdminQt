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

#include "removehostcommand.h"
#include "../../mainwindow.h"
#include "../../selectionmanager.h"
#include "../../settingsmanager.h"
#include "../../connectionprofile.h"
#include "xenlib/xen/network/connection.h"
#include "xenlib/xen/network/connectionsmanager.h"
#include "xenlib/xen/host.h"
#include "xenlib/xen/pool.h"
#include "xenlib/xen/xenobject.h"
#include "xenlib/xencache.h"
#include <QMessageBox>
#include <QDebug>
#include <QPointer>
#include <QTreeWidget>

RemoveHostCommand::RemoveHostCommand(MainWindow* mainWindow, QObject* parent) : HostCommand(mainWindow, parent)
{
}

bool RemoveHostCommand::CanRun() const
{
    return !this->getConnections().isEmpty();
}

void RemoveHostCommand::Run()
{
    QList<QPointer<XenConnection>> connections; // They may go away while the question is open
    QStringList names;
    for (XenConnection* connection : this->getConnections())
    {
        connections.append(connection);
        const QSharedPointer<Pool> pool = connection->GetCache() ? connection->GetCache()->GetPool() : QSharedPointer<Pool>();
        names.append(pool ? tr("pool '%1'").arg(pool->GetName()) : QString("'%1'").arg(connection->GetName()));
    }
    if (connections.isEmpty())
        return;

    const bool isOne = names.size() == 1;
    constexpr int maxNames = 10;
    QString list = QStringList(names.mid(0, maxNames)).join("\n");
    if (names.size() > maxNames)
        list += "\n" + tr("and %1 more").arg(names.size() - maxNames);

    QMessageBox msgBox(MainWindow::instance());
    msgBox.setWindowTitle(tr("Remove Host Connection"));
    msgBox.setText(isOne ? tr("Are you sure you want to remove the connection to %1?").arg(names.first())
                         : tr("Are you sure you want to remove these %1 connections?").arg(names.size()) + "\n\n" + list);
    msgBox.setInformativeText(isOne ? tr("This will remove it from your server list.\n"
                                         "You can add it back later by connecting to it again.")
                                    : tr("This will remove them from your server list.\n"
                                         "You can add them back later by connecting to them again."));
    msgBox.setIcon(QMessageBox::Question);
    msgBox.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
    msgBox.setDefaultButton(QMessageBox::No);
    if (msgBox.exec() != QMessageBox::Yes)
        return;

    for (const QPointer<XenConnection>& connection : connections)
    {
        if (!connection)
            continue;
        qDebug() << "RemoveHostCommand: Removing connection" << connection->GetHostname() << "(" << connection->GetPort() << ")";
        ForgetConnection(connection);
    }

    MainWindow::instance()->ShowStatusMessage(isOne ? tr("Removed connection to %1").arg(names.first())
                                                    : tr("Removed %1 connections").arg(names.size()), 5000);
    MainWindow::instance()->RefreshServerTree();
}

QString RemoveHostCommand::MenuText() const
{
    return "Remove Host from XenAdmin";
}

QList<XenConnection*> RemoveHostCommand::getConnections() const
{
    // C# selection.AllItemsAre<Host>(CanRun). A server that isn't connected has only its connection in the tree.
    QList<QVariant> items;
    SelectionManager* selection = this->GetSelectionManager();
    if (this->HasSelectionOverride())
    {
        for (const QSharedPointer<XenObject>& object : this->getSelectedObjects())
            items.append(QVariant::fromValue(object));
    } else if (selection)
    {
        for (QTreeWidgetItem* item : selection->SelectedItems())
            items.append(item->data(0, Qt::UserRole));
    }

    QList<XenConnection*> connections;
    for (const QVariant& item : items)
    {
        XenConnection* connection = nullptr;
        if (item.canConvert<XenConnection*>())
        {
            connection = item.value<XenConnection*>();
        } else
        {
            const QSharedPointer<Host> host = qSharedPointerDynamicCast<Host>(item.value<QSharedPointer<XenObject>>());
            connection = host ? host->GetConnection() : nullptr;
            if (connection && connection->IsConnected() && !host->IsMaster())
                return {};
        }
        if (!connection)
            return {};
        if (!connections.contains(connection))
            connections.append(connection);
    }
    return connections;
}

void RemoveHostCommand::ForgetConnection(XenConnection* connection)
{
    Xen::ConnectionsManager* connectionManager = Xen::ConnectionsManager::instance();
    if (!connection || !connectionManager)
        return;

    if (connection->IsConnected() || connection->InProgress())
        connection->EndConnect(true, false);

    const QString hostname = connection->GetHostname();
    const int port = connection->GetPort();
    const QList<ConnectionProfile> profiles = SettingsManager::instance().LoadConnectionProfiles();
    for (const ConnectionProfile& profile : profiles)
    {
        if (profile.GetHostname() == hostname && profile.GetPort() == port && !profile.GetName().isEmpty())
            SettingsManager::instance().RemoveConnectionProfile(profile.GetName());
    }

    connectionManager->RemoveConnection(connection);
    connection->DeleteLaterWhenIdle();

    SettingsManager::instance().Sync();
    MainWindow::instance()->SaveServerList();
}
