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

#ifndef EVACUATEHOSTDIALOG_H
#define EVACUATEHOSTDIALOG_H

#include <QDialog>
#include <QHash>
#include <QPointer>
#include <QSharedPointer>
#include <functional>
#include "xenlib/xen/asyncoperation.h"
#include "xenlib/xen/xenobjecttype.h"

class EvacuateHostAction;
class Host;
class Pool;
class QTreeWidgetItem;
class VM;
class XenConnection;

namespace Ui
{
    class EvacuateHostDialog;
}

/**
 * @brief Puts a server into maintenance mode
 *
 * Lists the VMs that run on it. For those that can't be migrated it says why, and offers to eject the CD or to suspend
 * or shut down the VM. If the server is the pool's coordinator, another one has to be chosen.
 *
 * C# Equivalent: XenAdmin.Dialogs.EvacuateHostDialog, without the recommendations of Workload Balancing
 */
class EvacuateHostDialog : public QDialog
{
    Q_OBJECT

    public:
        //! One dialog per server, as C# ShowPerXenObject: an open one is brought to the front. Closing it cancels what it does.
        //! @param login Runs everything that is done here if the connection's role is not enough
        static EvacuateHostDialog* ShowForHost(const QSharedPointer<Host>& host, const AsyncOperation::ElevatedLogin& login, QWidget* parent);
        static bool IsOpenFor(const QSharedPointer<Host>& host);

        //! What the dialog may do, to find out if another login is needed before it opens
        static QStringList RbacMethods();

    private:
        enum class Solution
        {
            None,
            EjectCD,
            Suspend,
            ShutDown
        };

        struct Row
        {
            QSharedPointer<VM> vm;
            QTreeWidgetItem* item = nullptr;
            Solution solution = Solution::None;
        };

        EvacuateHostDialog(const QSharedPointer<Host>& host, const AsyncOperation::ElevatedLogin& login, QWidget* parent);
        ~EvacuateHostDialog() override;

        void rebuild();
        void populateVMs(const QHash<QString, QStringList>& reasons);
        void populateHosts();
        void updateCoordinatorState();
        void updateButtons();
        //! @param vmRef The VM that can't be migrated, unless the error itself names it
        void showReason(const QStringList& error, const QString& vmRef = QString());
        void setSolution(Row& row, Solution solution, const QString& text, const QString& toolTip = QString());
        Solution suspendOrShutDown(const QSharedPointer<VM>& vm) const;
        bool isSolving(const Row& row) const;
        void solve(QTreeWidgetItem* item, int column);
        void evacuate();
        void onEvacuationEnded(AsyncOperation* operation);
        void showStatus(const QString& text, bool isError);
        void onCacheItemChanged(XenConnection* connection, XenObjectType type, const QString& ref);
        void onCacheSettled();
        //! What the scan's result depends on
        QStringList fingerprint() const;
        void run(AsyncOperation* operation, const std::function<void(AsyncOperation*)>& whenEnded);
        bool isEvacuating() const;

        static QString key(const QSharedPointer<Host>& host);
        static QHash<QString, QPointer<EvacuateHostDialog>> s_openDialogs;

        Ui::EvacuateHostDialog* ui;
        QSharedPointer<Host> m_host;
        QSharedPointer<Pool> m_pool;
        AsyncOperation::ElevatedLogin m_login;
        bool m_chooseCoordinator = false;
        QList<Row> m_rows;
        QHash<QString, QPointer<AsyncOperation>> m_solving; //!< By VM
        QPointer<AsyncOperation> m_scan;
        QPointer<AsyncOperation> m_evacuation;
        QString m_failure; //!< Why the last attempt failed; shown until the next one
        bool m_rebuildRequired = false;
        bool m_changesPending = false;
        bool m_disconnected = false;
        QStringList m_fingerprint;
};

#endif // EVACUATEHOSTDIALOG_H
