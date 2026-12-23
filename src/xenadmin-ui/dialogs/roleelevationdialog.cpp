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

#include "roleelevationdialog.h"
#include "ui_roleelevationdialog.h"
#include "actionprogressdialog.h"
#include "../mainwindow.h"
#include "xenlib/xen/actions/delegatedasyncoperation.h"
#include "xenlib/xen/failure.h"
#include "xenlib/xen/network/connection.h"
#include "xenlib/xen/pool.h"
#include "xenlib/xen/role.h"
#include "xenlib/xen/session.h"
#include "xenlib/xencache.h"
#include <QApplication>
#include <QDebug>
#include <QMessageBox>
#include <QMutex>
#include <QPushButton>
#include <QStyle>
#include <QThread>
#include <QThreadPool>
#include <QWaitCondition>
#include <algorithm>
#include <atomic>
#include <memory>

RoleElevationDialog::RoleElevationDialog(XenConnection* connection, const QList<QSharedPointer<Role>>& authorizedRoles, const QString& actionTitle, QWidget* parent)
    : QDialog(parent), ui(new Ui::RoleElevationDialog), m_connection(connection)
{
    this->ui->setupUi(this);
    this->setWindowTitle(QApplication::applicationName());
    this->ui->labelIcon->setPixmap(this->style()->standardIcon(QStyle::SP_MessageBoxWarning).pixmap(32, 32));

    // C# sorts them from the most powerful one
    QList<QSharedPointer<Role>> roles = authorizedRoles;
    std::sort(roles.begin(), roles.end(), [](const QSharedPointer<Role>& a, const QSharedPointer<Role>& b) { return a->Rank() > b->Rank(); });
    for (const QSharedPointer<Role>& role : std::as_const(roles))
        this->m_authorizedRoleNames.append(role->GetName());

    // A pool with a name; C# Helpers.IsPool
    const bool isPool = connection && connection->GetCache() && connection->GetCache()->GetPool();
    XenAPI::Session* session = connection ? connection->GetSession() : nullptr;
    const QString userName = session ? session->GetUsername() : QString();
    this->ui->labelCurrentActionValue->setText(actionTitle);
    this->ui->labelCurrentAction->setVisible(!actionTitle.isEmpty());
    this->ui->labelCurrentActionValue->setVisible(!actionTitle.isEmpty());
    this->ui->labelServer->setText(isPool ? tr("Pool:") : tr("Server:"));
    this->ui->labelServerValue->setText(connection ? connection->GetName() : QString());
    this->ui->labelCurrentUserValue->setText(userName.isEmpty() ? tr("<unknown AD user>") : userName);
    this->ui->labelCurrentRoleValue->setText(Role::FriendlyList(Role::SessionRoles(connection)));
    this->ui->labelRequiredRoleValue->setText(Role::FriendlyList(roles));

    this->ui->buttonBox->addButton(this->ui->buttonAuthorize, QDialogButtonBox::ActionRole);
    this->ui->buttonAuthorize->setDefault(true);
    connect(this->ui->buttonAuthorize, &QPushButton::clicked, this, &RoleElevationDialog::onAuthorizeClicked);
    connect(this->ui->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(this->ui->textBoxUsername, &QLineEdit::textChanged, this, &RoleElevationDialog::updateButtons);
    connect(this->ui->textBoxPassword, &QLineEdit::textChanged, this, &RoleElevationDialog::updateButtons);
    this->updateButtons();
    this->ui->textBoxUsername->setFocus();
}

RoleElevationDialog::~RoleElevationDialog()
{
    delete this->ui;
}

void RoleElevationDialog::updateButtons()
{
    this->ui->buttonAuthorize->setEnabled(!this->ui->textBoxUsername->text().trimmed().isEmpty() && !this->ui->textBoxPassword->text().isEmpty());
}

void RoleElevationDialog::showError(const QString& title, const QString& message)
{
    QMessageBox::critical(this, title, message);
    this->ui->textBoxPassword->setFocus();
    this->ui->textBoxPassword->selectAll();
}

void RoleElevationDialog::onAuthorizeClicked()
{
    struct Result
    {
        bool authorized = false;
        bool roleRefused = false;
        QString error;
        QString sessionId;
        std::atomic<bool> abandoned{false};
    };
    const auto result = std::make_shared<Result>();
    const QString userName = this->ui->textBoxUsername->text().trimmed();
    const QString password = this->ui->textBoxPassword->text();

    auto* login = new DelegatedAsyncOperation(this->m_connection, tr("Authorizing User"), tr("Checking user name and password..."), true,
                                  [result, userName, password, roles = this->m_authorizedRoleNames](DelegatedAsyncOperation* self)
    {
        // Logs itself out, unless it is handed over
        XenAPI::Session session(self->GetSession()->GetConnection());
        if (!session.Login(userName, password))
        {
            const QStringList description = session.GetLastErrorDescription();
            result->roleRefused = description.value(0) == Failure::RBAC_PERMISSION_DENIED;
            result->error = description.isEmpty() ? session.GetLastError() : Failure(description).message();
            return;
        }

        const QStringList permissions = session.GetPermissions();
        result->authorized = session.IsLocalSuperuser() || std::any_of(roles.begin(), roles.end(), [&permissions](const QString& role)
        {
            return permissions.contains(role, Qt::CaseInsensitive);
        });
        result->roleRefused = !result->authorized;
        if (result->authorized && !result->abandoned)
        {
            result->sessionId = session.GetSessionID();
            session.SetOwnsSessionToken(false);
        }
    });

    // The window this dialog belongs to can go away meanwhile, and takes both dialogs with it
    const QPointer<RoleElevationDialog> self(this);
    QPointer<ActionProgressDialog> progress = new ActionProgressDialog(login, this);
    progress->setShowCancel(false);
    progress->setShowTryAgainMessage(false);
    progress->exec();
    const bool completed = login->IsCompleted();
    login->deleteLater();
    if (!self)
    {
        result->abandoned = true;
        return;
    }
    delete progress;
    if (!completed)
        return; // The progress dialog has shown the error

    if (result->authorized)
    {
        this->m_login = {userName, password, result->sessionId};
        this->accept();
        return;
    }

    qInfo() << "RoleElevationDialog: The other user was not authorized:" << (result->roleRefused ? QString("role") : result->error);
    if (result->roleRefused)
        this->showError(tr("Permission Denied"), tr("The user you have entered is not authorized to complete this action"));
    else
        this->showError(this->windowTitle(), tr("%1 was unable to authorize the action as %2.\n\n%3").arg(QApplication::applicationName(), userName, result->error));
}

void RoleElevationDialog::InstallHandler()
{
    AsyncOperation::SetElevatedLoginHandler([](const QList<QSharedPointer<Role>>& allowedRoles, XenConnection* connection, const QString& title, AsyncOperation::ElevatedLogin& login)
    {
        const auto ask = [allowedRoles, title, connection = QPointer<XenConnection>(connection)](AsyncOperation::ElevatedLogin& login)
        {
            // C# uses the last form that was opened (CA-337323)
            QWidget* parent = QApplication::activeModalWidget();
            QPointer<RoleElevationDialog> dialog = new RoleElevationDialog(connection, allowedRoles, title, parent ? parent : MainWindow::instance());
            const bool accepted = dialog->exec() == QDialog::Accepted;
            if (!dialog)
                return false; // Its parent was closed
            if (accepted)
                login = dialog->GetLogin();
            delete dialog;
            return accepted;
        };

        if (QThread::currentThread() == qApp->thread())
            return ask(login);

        // The user's answer is awaited on the operation's thread. Let the pool start another thread meanwhile:
        // the login needs one too, and all of them could be waiting here.
        struct ReleasedThread
        {
            ReleasedThread() { QThreadPool::globalInstance()->releaseThread(); }
            ~ReleasedThread() { QThreadPool::globalInstance()->reserveThread(); }
        } releasedThread;

        // One question at a time
        static QMutex oneAtATime;
        QMutexLocker onlyMe(&oneAtATime);

        struct Answer
        {
            QMutex mutex;
            QWaitCondition ready;
            bool given = false;
            bool accepted = false;
            AsyncOperation::ElevatedLogin login;
        };
        const auto answer = std::make_shared<Answer>();
        QMetaObject::invokeMethod(qApp, [ask, answer]()
        {
            AsyncOperation::ElevatedLogin login;
            const bool accepted = ask(login);
            QMutexLocker locker(&answer->mutex);
            answer->accepted = accepted;
            answer->login = login;
            answer->given = true;
            answer->ready.wakeAll();
        }, Qt::QueuedConnection);

        QMutexLocker locker(&answer->mutex);
        while (!answer->given)
        {
            // The program waits for this thread when it exits, but nobody answers anymore
            if (QCoreApplication::closingDown())
                return false;
            answer->ready.wait(&answer->mutex, 200);
        }
        login = answer->login;
        return answer->accepted;
    });
}
