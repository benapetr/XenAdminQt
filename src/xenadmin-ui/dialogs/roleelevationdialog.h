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

#ifndef ROLEELEVATIONDIALOG_H
#define ROLEELEVATIONDIALOG_H

#include <QDialog>
#include <QList>
#include <QPointer>
#include <QSharedPointer>
#include "xenlib/xen/asyncoperation.h"

class Role;
class XenConnection;

namespace Ui
{
    class RoleElevationDialog;
}

/**
 * @brief Says that the current user's role does not allow an action, and offers to run it as another user
 *
 * C# Equivalent: XenAdmin.Dialogs.RoleElevationDialog
 */
class RoleElevationDialog : public QDialog
{
    Q_OBJECT

    public:
        RoleElevationDialog(XenConnection* connection, const QList<QSharedPointer<Role>>& authorizedRoles, const QString& actionTitle, QWidget* parent = nullptr);
        ~RoleElevationDialog() override;

        //! The login that was authorized, once the dialog is accepted. It has to be logged out by the caller.
        AsyncOperation::ElevatedLogin GetLogin() const { return this->m_login; }

        //! Show this dialog for operations that need another role
        //! (C# WinformsXenAdminConfigProvider.GetElevatedSession)
        static void InstallHandler();

    private slots:
        void onAuthorizeClicked();
        void updateButtons();

    private:
        void showError(const QString& title, const QString& message);

        Ui::RoleElevationDialog* ui;
        QPointer<XenConnection> m_connection;
        QStringList m_authorizedRoleNames;
        AsyncOperation::ElevatedLogin m_login;
};

#endif // ROLEELEVATIONDIALOG_H
