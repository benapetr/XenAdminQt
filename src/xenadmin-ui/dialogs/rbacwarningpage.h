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

#ifndef RBACWARNINGPAGE_H
#define RBACWARNINGPAGE_H

#include <QList>
#include <QPointer>
#include <QStringList>
#include <QWizardPage>
#include <functional>

class QGridLayout;
class QLabel;
class XenConnection;

//! Something a wizard needs that the user's role may not allow
struct WizardRbacCheck
{
    QString warningMessage; //!< What the user can't do; %1 is their role
    QStringList methods;    //!< The calls it takes, see Role::ValidRoles()
    bool blocking = true;   //!< The user can't go on without it
    std::function<void()> warningAction = {}; //!< For checks that don't block: turns off what the user can't do
};

/**
 * @brief Wizard page that tells the user what their role does not allow
 *
 * Qt equivalent of C# RBACWarningPage. Wizards show it only if Role::ConnectionRequiresRbac().
 * Unlike the check that every AsyncOperation makes, it comes before the user has filled the
 * wizard in.
 */
class RbacWarningPage : public QWizardPage
{
    Q_OBJECT

    public:
        explicit RbacWarningPage(QWidget* parent = nullptr);

        void SetDescription(const QString& description);

        //! Replaces all checks
        void SetPermissionChecks(const QList<XenConnection*>& connections, const QList<WizardRbacCheck>& checks);
        //! Adds to the checks of the connection
        void AddPermissionChecks(XenConnection* connection, const QList<WizardRbacCheck>& checks);

        void initializePage() override;
        bool isComplete() const override;
        bool validatePage() override;

    private:
        enum class Result
        {
            Ok,
            Warning,
            Failed
        };

        struct ConnectionChecks
        {
            QPointer<XenConnection> connection;
            QList<WizardRbacCheck> checks;
        };

        void refresh();
        void onConnectionChanged();
        void addRow(const QString& text, const QString& icon, bool bold = false);

        QList<ConnectionChecks> m_checks;
        bool m_blocked = false;
        QLabel* m_description;
        QLabel* m_clickNext;
        QWidget* m_rows = nullptr;
        QGridLayout* m_rowsLayout = nullptr;
        class QScrollArea* m_scrollArea;
};

#endif // RBACWARNINGPAGE_H
