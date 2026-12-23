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

#include "rbacwarningpage.h"
#include "xenlib/xen/network/connection.h"
#include "xenlib/xen/role.h"
#include "xenlib/xen/session.h"
#include <QGridLayout>
#include <QIcon>
#include <QLabel>
#include <QScrollArea>
#include <QVBoxLayout>
#include <algorithm>

RbacWarningPage::RbacWarningPage(QWidget* parent) : QWizardPage(parent)
{
    this->setTitle(tr("Permission Checks"));

    this->m_description = new QLabel(tr("Before you can proceed through this wizard, role-based security checks are made to ensure that you have "
                                        "sufficient privileges to use all the features in this wizard."), this);
    this->m_description->setWordWrap(true);
    this->m_scrollArea = new QScrollArea(this);
    this->m_scrollArea->setWidgetResizable(true);
    this->m_clickNext = new QLabel(tr("Click Next to continue."), this);

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->addWidget(this->m_description);
    layout->addWidget(this->m_scrollArea, 1);
    layout->addWidget(this->m_clickNext);
}

void RbacWarningPage::SetDescription(const QString& description)
{
    this->m_description->setText(description);
}

void RbacWarningPage::SetPermissionChecks(const QList<XenConnection*>& connections, const QList<WizardRbacCheck>& checks)
{
    for (const ConnectionChecks& entry : std::as_const(this->m_checks))
    {
        if (entry.connection)
            disconnect(entry.connection, nullptr, this, nullptr);
    }
    this->m_checks.clear();
    this->m_blocked = false;

    for (XenConnection* connection : connections)
        this->AddPermissionChecks(connection, checks);
    if (this->isVisible())
        this->refresh();
}

void RbacWarningPage::AddPermissionChecks(XenConnection* connection, const QList<WizardRbacCheck>& checks)
{
    if (!connection)
        return;
    for (ConnectionChecks& entry : this->m_checks)
    {
        if (entry.connection == connection)
        {
            // The same checks twice: the source and the destination are the same pool
            for (const WizardRbacCheck& check : checks)
            {
                const bool known = std::any_of(entry.checks.cbegin(), entry.checks.cend(), [&check](const WizardRbacCheck& other)
                                               { return other.warningMessage == check.warningMessage && other.methods == check.methods; });
                if (!known)
                    entry.checks.append(check);
            }
            return;
        }
    }
    this->m_checks.append({connection, checks});

    // The user may be somebody else after a reconnection. The roles are in the cache.
    connect(connection, &XenConnection::CachePopulated, this, &RbacWarningPage::onConnectionChanged);
    connect(connection, &XenConnection::ConnectionStateChanged, this, &RbacWarningPage::onConnectionChanged);
}

void RbacWarningPage::initializePage()
{
    QWizardPage::initializePage();
    this->refresh();
}

bool RbacWarningPage::isComplete() const
{
    return !this->m_blocked && QWizardPage::isComplete();
}

bool RbacWarningPage::validatePage()
{
    // Some wizards enable the Next button themselves
    return !this->m_blocked && QWizardPage::validatePage();
}

void RbacWarningPage::onConnectionChanged()
{
    if (this->isVisible())
        this->refresh();
}

void RbacWarningPage::refresh()
{
    this->m_rows = new QWidget;
    this->m_rowsLayout = new QGridLayout(this->m_rows);
    this->m_rowsLayout->setColumnStretch(1, 1);
    this->m_blocked = false;

    for (const ConnectionChecks& entry : std::as_const(this->m_checks))
    {
        XenConnection* connection = entry.connection;
        const XenAPI::Session* session = connection ? connection->GetSession() : nullptr;
        if (!session || !session->IsLoggedIn())
        {
            this->m_blocked = true;
            this->addRow(connection ? tr("Disconnected from '%1'.").arg(connection->GetName()) : tr("Disconnected."), ":/icons/error_16.png");
            continue;
        }

        QList<QPair<QString, bool>> missing; // The message, and if it blocks
        for (const WizardRbacCheck& check : entry.checks)
        {
            if (Role::SessionCanPerform(connection, check.methods))
                continue;
            missing.append({check.warningMessage.arg(Role::SessionHighestRole(connection)), check.blocking});
            this->m_blocked |= check.blocking;
        }
        const bool failed = std::any_of(missing.cbegin(), missing.cend(), [](const QPair<QString, bool>& row) { return row.second; });

        this->addRow(tr("Checking permissions for %1 (%2) in '%3' ... %4").arg(session->UserFriendlyName(), Role::SessionRoleDescription(connection), connection->GetName(),
                                                                                failed ? tr("Failed") : missing.isEmpty() ? tr("OK") : tr("Warning")), QString(), true);
        if (missing.isEmpty())
            this->addRow(tr("Check complete, you have full access to the features in this wizard."), ":/icons/tick_16.png");
        for (const auto& row : std::as_const(missing))
        {
            // What only limits the wizard doesn't matter if it can't be used at all
            if (row.second || !failed)
                this->addRow(row.first, row.second ? ":/icons/error_16.png" : ":/icons/alert-warning.png");
        }

        if (failed)
            continue;
        for (const WizardRbacCheck& check : entry.checks)
        {
            if (check.warningAction && !Role::SessionCanPerform(connection, check.methods))
                check.warningAction();
        }
    }

    this->m_rowsLayout->setRowStretch(this->m_rowsLayout->rowCount(), 1);
    this->m_scrollArea->setWidget(this->m_rows); // deletes the previous one
    this->m_clickNext->setVisible(!this->m_blocked);
    emit this->completeChanged();
}

void RbacWarningPage::addRow(const QString& text, const QString& icon, bool bold)
{
    const int row = this->m_rowsLayout->rowCount();
    QLabel* label = new QLabel(text, this->m_rows);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    if (bold)
    {
        QFont font = label->font();
        font.setBold(true);
        label->setFont(font);
        this->m_rowsLayout->addWidget(label, row, 0, 1, 2);
        return;
    }
    QLabel* iconLabel = new QLabel(this->m_rows);
    iconLabel->setPixmap(QIcon(icon).pixmap(16, 16));
    this->m_rowsLayout->addWidget(iconLabel, row, 0, Qt::AlignTop);
    this->m_rowsLayout->addWidget(label, row, 1);
}
