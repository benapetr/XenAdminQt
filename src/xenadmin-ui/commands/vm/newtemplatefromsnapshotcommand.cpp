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

#include "newtemplatefromsnapshotcommand.h"
#include "xenlib/xen/actions/vm/vmcloneaction.h"
#include "xenlib/xen/actions/delegatedasyncoperation.h"
#include "xenlib/xen/xenapi/xenapi_VM.h"
#include "xenlib/xen/network/connection.h"
#include "xenlib/xen/vm.h"
#include "xenlib/xencache.h"
#include "../../mainwindow.h"
#include <QMessageBox>
#include <QInputDialog>
#include <QSet>

NewTemplateFromSnapshotCommand::NewTemplateFromSnapshotCommand(MainWindow* mainWindow, QObject* parent) : Command(mainWindow, parent)
{
}

NewTemplateFromSnapshotCommand::NewTemplateFromSnapshotCommand(const QString& snapshotRef, XenConnection* connection, MainWindow* mainWindow, QObject* parent)
    : Command(mainWindow, parent), m_snapshotRef(snapshotRef), m_connection(connection)
{
}

bool NewTemplateFromSnapshotCommand::CanRun() const
{
    QString vmRef = !this->m_snapshotRef.isEmpty() ? this->m_snapshotRef : this->getSelectedObjectRef();
    XenObjectType type = !this->m_snapshotRef.isEmpty() ? XenObjectType::VM : this->getSelectedObjectType();

    if (vmRef.isEmpty() || type != XenObjectType::VM)
    {
        return false;
    }

    XenConnection* connection = this->m_connection;
    if (!connection)
    {
        QSharedPointer<XenObject> selectedObject = this->GetObject();
        connection = selectedObject ? selectedObject->GetConnection() : nullptr;
    }
    XenCache* cache = connection ? connection->GetCache() : nullptr;
    if (!cache)
        return false;

    QSharedPointer<VM> snapshot = cache->ResolveObject<VM>(XenObjectType::VM, vmRef);
    if (!snapshot)
        return false;

    return snapshot->IsSnapshot();
}

void NewTemplateFromSnapshotCommand::Run()
{
    QString vmRef = !this->m_snapshotRef.isEmpty() ? this->m_snapshotRef : this->getSelectedObjectRef();
    XenObjectType type = !this->m_snapshotRef.isEmpty() ? XenObjectType::VM : this->getSelectedObjectType();

    if (vmRef.isEmpty() || type != XenObjectType::VM)
        return;

    XenConnection* conn = this->m_connection;
    if (!conn)
    {
        QSharedPointer<XenObject> selectedObject = this->GetObject();
        conn = selectedObject ? selectedObject->GetConnection() : nullptr;
    }

    if (!conn || !conn->IsConnected())
    {
        QMessageBox::warning(MainWindow::instance(), tr("Not Connected"), tr("Not connected to XenServer"));
        return;
    }

    // Create VM object for the snapshot
    QSharedPointer<VM> snapshot = conn->GetCache()->ResolveObject<VM>(XenObjectType::VM, vmRef);

    if (!snapshot)
    {
        QMessageBox::warning(MainWindow::instance(), tr("Snapshot not found"), tr("Snapshot not found in XenCache"));
        return;
    }

    if (!snapshot->IsSnapshot())
    {
        QMessageBox::warning(MainWindow::instance(), tr("Not a Snapshot"), tr("Selected item is not a VM snapshot"));
        return;
    }

    QString snapshotName = snapshot->GetName();
    QString defaultName = this->generateUniqueName(snapshotName);

    // Prompt for template name
    bool ok;
    QString templateName = QInputDialog::getText(MainWindow::instance(),
                                                 tr("Create Template from Snapshot"),
                                                 tr("Enter a name for the new template:"),
                                                 QLineEdit::Normal,
                                                 defaultName,
                                                 &ok);

    if (!ok || templateName.isEmpty())
        return;

    // Create description for the template
    QString description = tr("Template created from snapshot '%1'").arg(snapshotName);

    // Create VMCloneAction
    VMCloneAction* action = new VMCloneAction(snapshot, templateName, description, MainWindow::instance());
    action->SetCreateTemplate(true);

    // Connect completion signal
    connect(action, &AsyncOperation::completed, MainWindow::instance(), [=]()
    {
        if (action->GetState() == AsyncOperation::Completed)
        {
            // C# action_Completed: mark the new template as "instant" (other_config:instant=true,
            // see VM::IsInstantTemplate). The clone action doesn't wait for the template to reach
            // the cache, so this works on the ref rather than through SetVMOtherConfigAction.
            const QString templateRef = action->GetResult();
            if (!templateRef.isEmpty())
            {
                auto* markInstant = new DelegatedAsyncOperation(
                    conn,
                    tr("Updating VM configuration"),
                    tr("Updating VM configuration..."),
                    true,
                    [templateRef](DelegatedAsyncOperation* operation)
                    {
                        // add_to_other_config fails on an existing key, and the clone may
                        // have inherited one from the snapshot; removing a missing key is fine
                        XenAPI::VM::remove_from_other_config(operation->GetSession(), templateRef, "instant");
                        XenAPI::VM::add_to_other_config(operation->GetSession(), templateRef, "instant", "true");
                    },
                    MainWindow::instance());
                markInstant->AddApiMethodToRoleCheck("VM.remove_from_other_config", "instant");
                markInstant->AddApiMethodToRoleCheck("VM.add_to_other_config", "instant");
                markInstant->RunAsync(true);
            }

            MainWindow::instance()->ShowStatusMessage(
                tr("Template '%1' created from snapshot").arg(templateName), 5000);
        } else if (action->GetState() == AsyncOperation::Failed)
        {
            QMessageBox::critical(MainWindow::instance(), tr("Error"), tr("Failed to create template from snapshot:\n%1").arg(action->GetErrorMessage()));
        }

        action->deleteLater();
    });

    // Run action asynchronously
    action->RunAsync();
}

QString NewTemplateFromSnapshotCommand::MenuText() const
{
    return tr("Create &Template from Snapshot...");
}

QString NewTemplateFromSnapshotCommand::generateUniqueName(const QString& snapshotName) const
{
    const QString baseName = tr("Template from '%1'").arg(snapshotName);
    XenConnection* conn = this->m_connection;
    if (!conn)
    {
        QSharedPointer<XenObject> selectedObject = this->GetObject();
        conn = selectedObject ? selectedObject->GetConnection() : nullptr;
    }
    if (!conn || !conn->GetCache())
        return baseName;

    QSet<QString> takenNames;
    for (const QSharedPointer<VM>& vm : conn->GetCache()->GetAll<VM>())
        takenNames.insert(vm->GetName());

    QString name = baseName;
    int suffix = 1;
    while (takenNames.contains(name))
        name = tr("%1 (%2)").arg(baseName).arg(suffix++);

    return name;
}
