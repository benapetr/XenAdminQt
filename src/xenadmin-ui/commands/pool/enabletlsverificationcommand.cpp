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

#include "enabletlsverificationcommand.h"
#include "../../mainwindow.h"
#include "../../dialogs/warningdialogs/warningdialog.h"
#include "xenlib/xen/actions/delegatedasyncoperation.h"
#include "xenlib/xen/host.h"
#include "xenlib/xen/network/connection.h"
#include "xenlib/xen/pool.h"
#include "xenlib/xen/role.h"
#include "xenlib/xen/xenapi/xenapi_Pool.h"
#include "xenlib/xencache.h"
#include <QPointer>
#include <QSet>
#include <algorithm>

namespace
{
    const char* const kMethod = "pool.enable_tls_verification";

    QString warning()
    {
        return EnableTlsVerificationCommand::tr("Before enabling certificate verification ensure that there are no operations running in the pool, "
                                                "otherwise they will be interrupted.");
    }

    WarningDialog* createDialog(const QString& message, QWidget* parent)
    {
        return new WarningDialog(message, EnableTlsVerificationCommand::tr("Certificate Verification"),
                                 {{EnableTlsVerificationCommand::tr("&Yes, Enable certificate verification"), WarningDialog::Result::Yes},
                                  {EnableTlsVerificationCommand::tr("&No"), WarningDialog::Result::No}}, parent);
    }
}

EnableTlsVerificationCommand::EnableTlsVerificationCommand(MainWindow* mainWindow, QObject* parent) : Command(mainWindow, parent)
{
}

QString EnableTlsVerificationCommand::MenuText() const
{
    return tr("Enable Certificate Veri&fication");
}

XenConnection* EnableTlsVerificationCommand::selectedConnection() const
{
    const QList<QSharedPointer<XenObject>> objects = this->getSelectedObjects();
    if (objects.size() != 1 || !objects.first())
        return nullptr;
    const XenObjectType type = objects.first()->GetObjectType();
    return type == XenObjectType::Pool || type == XenObjectType::Host ? objects.first()->GetConnection() : nullptr;
}

bool EnableTlsVerificationCommand::IsApplicable(XenConnection* connection)
{
    if (!connection || !connection->IsConnected() || !connection->GetCache())
        return false;

    const QSharedPointer<Pool> pool = connection->GetCache()->GetPoolOfOne();
    const QList<QSharedPointer<Host>> hosts = connection->GetCache()->GetAll<Host>(XenObjectType::Host);
    return pool && !pool->TLSVerificationEnabled() && !hosts.isEmpty() &&
           Host::CloudOrGreater(connection) && Host::XapiEqualOrGreater(connection, "1.290.0") &&
           std::none_of(hosts.begin(), hosts.end(), [](const QSharedPointer<Host>& host) { return host && host->RestrictCertificateVerification(); });
}

QString EnableTlsVerificationCommand::cantRunReason(XenConnection* connection)
{
    const QSharedPointer<Pool> pool = connection->GetCache()->GetPoolOfOne();
    const QVariantList operations = pool->CurrentOperations().values();
    if (pool->HAEnabled())
        return tr("You cannot enable certificate verification when HA is on.");
    if (operations.contains("ha_enable"))
        return tr("You cannot enable certificate verification while HA is being enabled on the pool.");
    if (operations.contains("ha_disable"))
        return tr("You cannot enable certificate verification while HA is being disabled on the pool.");
    if (operations.contains("cluster_create"))
        return tr("You cannot enable certificate verification while the pool is in the process of creating a cluster.");
    if (operations.contains("designate_new_master"))
        return tr("You cannot enable certificate verification while a new coordinator is being nominated in the pool.");
    if (pool->GetOtherConfig().contains("rolling_upgrade_in_progress"))
        return tr("You cannot enable certificate verification while a rolling pool upgrade is in progress.");
    return QString();
}

QString EnableTlsVerificationCommand::GetCantRunReason() const
{
    XenConnection* connection = this->selectedConnection();
    return IsApplicable(connection) ? cantRunReason(connection) : QString();
}

bool EnableTlsVerificationCommand::CanRun() const
{
    XenConnection* connection = this->selectedConnection();
    return IsApplicable(connection) && cantRunReason(connection).isEmpty();
}

void EnableTlsVerificationCommand::Run()
{
    if (!this->CanRun())
        return;

    const QPointer<XenConnection> connection = this->selectedConnection();
    if (!Command::CheckRole(connection, {kMethod}, tr("Certificate Verification"),
                            tr("A %1 user does not have sufficient permissions to enable certificate verification. Please login using an account "
                               "with one of the following roles:\n\n%2")))
        return;

    const QScopedPointer<WarningDialog> dialog(createDialog(warning() + "\n\n" + tr("Do you want to continue?"), MainWindow::instance()));
    dialog->exec();
    if (dialog->GetResult() == WarningDialog::Result::Yes && IsApplicable(connection))
        enable(connection);
}

void EnableTlsVerificationCommand::enable(XenConnection* connection)
{
    const QSharedPointer<Pool> pool = connection->GetCache()->GetPoolOfOne();
    DelegatedAsyncOperation* action = new DelegatedAsyncOperation(connection, tr("Enabling certificate verification on %1...").arg(connection->GetName()),
        tr("Enabling certificate verification..."), [](DelegatedAsyncOperation* self)
        {
            XenAPI::Pool::enable_tls_verification(self->GetSession());
            self->SetDescription(EnableTlsVerificationCommand::tr("Completed"));
        });
    action->SetPool(pool);
    action->AddApiMethodToRoleCheck(kMethod);
    action->RunAsync(true);
}

void EnableTlsVerificationCommand::OfferAfterConnecting(MainWindow* mainWindow, XenConnection* connection)
{
    if (!IsApplicable(connection) || !cantRunReason(connection).isEmpty() || !Role::SessionCanPerform(connection, QString(kMethod)))
        return;

    static QSet<QString> offered;
    const QString pool = connection->GetCache()->GetPoolOfOne()->GetUUID();
    if (offered.contains(pool))
        return;
    offered.insert(pool);

    // Doesn't wait for the answer, because several servers may be connected to at the same time
    WarningDialog* dialog = createDialog(tr("Certificate verification is not enabled on '%1'. Would you like to enable it now?").arg(connection->GetName()) +
                                         "\n\n" + warning(), mainWindow);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    const QPointer<XenConnection> guard(connection);
    connect(dialog, &QDialog::finished, mainWindow, [dialog, guard]()
    {
        if (dialog->GetResult() == WarningDialog::Result::Yes && guard && IsApplicable(guard) && cantRunReason(guard).isEmpty())
            enable(guard);
    });
    connect(connection, &XenConnection::BeforeConnectionEnd, dialog, &QDialog::close);
    dialog->open();
}
