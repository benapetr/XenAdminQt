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

#ifndef EXITMAINTENANCEMODEDIALOG_H
#define EXITMAINTENANCEMODEDIALOG_H

#include <QDialog>
#include <QList>
#include <QSharedPointer>

class Host;
class VM;

namespace Ui
{
    class ExitMaintenanceModeDialog;
}

/**
 * @brief Lists the VMs that ran on a server before it entered maintenance mode, and asks if they are to come back
 *
 * C# Equivalent: XenAdmin.Dialogs.ExitMaintenanceModeDialog
 */
class ExitMaintenanceModeDialog : public QDialog
{
    Q_OBJECT

    public:
        ExitMaintenanceModeDialog(const QSharedPointer<Host>& host, const QList<QSharedPointer<VM>>& vms, QWidget* parent = nullptr);
        ~ExitMaintenanceModeDialog() override;

        //! Once the dialog is accepted: false if the VMs stay where they are
        bool RestoreVMs() const { return this->m_restore; }

        //! The VMs that were on the server and aren't now
        static QList<QSharedPointer<VM>> VMsToRestore(const QSharedPointer<Host>& host);

    private:
        void buildList();

        Ui::ExitMaintenanceModeDialog* ui;
        QSharedPointer<Host> m_host;
        QList<QSharedPointer<VM>> m_vms;
        bool m_restore = false;
};

#endif // EXITMAINTENANCEMODEDIALOG_H
