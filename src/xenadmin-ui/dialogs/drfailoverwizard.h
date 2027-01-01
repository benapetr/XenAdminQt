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

// C# equivalents: xenadmin/XenAdmin/Wizards/DRWizards

#ifndef DRFAILOVERWIZARD_H
#define DRFAILOVERWIZARD_H

#include "xenlib/xen/actions/dr/dractions.h"
#include "xenlib/xen/actions/dr/drprecheckaction.h"
#include <QPointer>
#include <QSharedPointer>
#include <QWizard>

namespace Ui
{
    class DrFailoverWizard;
}

class DrWizardPage;
class Pool;
class SR;
class WizardNavigationPane;

/*!
 * \brief Recovers the VMs of another pool from its mirrored storage
 *
 * What the wizard attached or turned off for that is undone in cleanUp(), when the user leaves the progress page or
 * closes the wizard. After a test, this also deletes what was recovered.
 */
class DrFailoverWizard : public QWizard
{
    Q_OBJECT

    public:
        //! In the order of the pages in the .ui file
        enum PageIds
        {
            Page_Rbac, // Only if the user has a role
            Page_Welcome,
            Page_First,
            Page_Storage,
            Page_Appliances,
            Page_Precheck,
            Page_Recover,
            Page_Report
        };

        explicit DrFailoverWizard(QSharedPointer<Pool> pool, QWidget* parent = nullptr);
        ~DrFailoverWizard() override;

        //! Shows the pool's wizard, raising it if it's already open (C# ShowPerConnectionWizard)
        static void ShowFor(QSharedPointer<Pool> pool, QWidget* parent);

        bool validateCurrentPage() override;

    public slots:
        void reject() override;

    protected:
        void initializePage(int id) override;
        void cleanupPage(int id) override;

    private:
        struct Task
        {
            QString ref;
            QString srNames;
        };

        // Runs the action and shows its progress. Returns whether it succeeded, the user has seen the error if not
        bool run(AsyncOperation* action, bool canCancel);
        void updateTexts();

        // Locate Mirrored SRs
        void checkPoolSrs();
        void addSrRow(const DrSrInfo& sr, const QString& type, bool checked);
        void findSrs(bool iscsi);
        void updateStoragePage();
        QStringList tickedSrs() const;
        bool attachDevice(const DrDevice& device);
        bool attachKnownSr(const QSharedPointer<SR>& sr);
        bool loadMetadata();

        // Select vApps & VMs
        void populateAppliances();
        void updateAppliancesPage();
        QList<DrPoolMetadata> selection() const;

        // Pre-checks
        void runPrechecks();
        void showPrechecks();
        void solve(const QList<DrCheckResult>& problems);
        bool solveOne(const DrCheckResult& problem);
        bool shutDown(const DrCheckResult& problem);
        bool attachMissingSr(const DrMissingSr& sr);

        // Progress
        void startRecovery();
        void recoverNextPool();
        void startRecovered();
        void finishRecovery();
        void setRow(int row, const QString& status, const QIcon& icon);
        void rowEnded(int row, const QString& error);

        // Summary
        void reportStart();
        void report(const QString& line, int indent = 0);
        void reportResult(const QString& title, const QString& error);
        void runForReport(AsyncOperation* action);
        void cleanUp();

        Ui::DrFailoverWizard* ui;
        QSharedPointer<Pool> m_pool;
        QPointer<XenConnection> m_connection;
        WizardNavigationPane* m_navigationPane;
        DrWizardType m_type = DrWizardType::Failover;
        bool m_connectionLost = false;

        QPointer<DrGetSupportedSrsAction> m_srCheck;
        QList<DrDevice> m_devices; //!< Found with "Find Storage Repositories"
        QList<DrPoolMetadata> m_pools;
        QList<DrPoolMetadata> m_selection;

        QPointer<DrPrecheckAction> m_precheck;
        QList<DrCheckResult> m_checks;

        QPointer<AsyncOperation> m_recovery; //!< What runs on the progress page
        bool m_recoveryCancelled = false;
        int m_nextPool = 0;
        int m_nextRow = 0; //!< The first one of the next pool
        int m_rowsEnded = 0;
        int m_rowsFailed = 0;
        QStringList m_recoveredVms;        //!< uuids, without those in vApps
        QStringList m_recoveredAppliances; //!< uuids

        // What there is to undo
        QList<Task> m_tasks;
        QStringList m_introducedSrs;
        QStringList m_haHeartbeatSrs;
        qint64 m_haFailuresToTolerate = 0;
        bool m_haTurnedOff = false;
        bool m_cleanedUp = false;

        QStringList m_report;
};

#endif // DRFAILOVERWIZARD_H
