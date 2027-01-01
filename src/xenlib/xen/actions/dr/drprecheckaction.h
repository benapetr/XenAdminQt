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

// C# equivalents: xenadmin/XenAdmin/Diagnostics/Checks/DR and the worker of DRFailoverWizardPrecheckPage.cs

#ifndef DRPRECHECKACTION_H
#define DRPRECHECKACTION_H

#include "../../asyncoperation.h"
#include "drdatabase.h"

enum class DrWizardType
{
    Failover,
    Failback,
    DryRun //!< A test failover: what was recovered is removed in the end
};

//! An SR that a VM or a vApp needs
struct XENLIB_EXPORT DrMissingSr
{
    QString uuid;
    QString name;
    QString type;
    QVariantMap deviceConfig; //!< Only for SRs on Fibre Channel, where it is the same in each pool
};

//! What came out for one check
struct XENLIB_EXPORT DrCheckResult
{
    enum Problem
    {
        None,
        HaEnabled,
        Running,          //!< To be shut down: appliance or vms, on that connection
        NewerExists,      //!< The vms have to be deleted
        WillBeReplaced,   //!< Only a warning
        StorageMissing,   //!< missingSrs have to be attached
        StorageDetached,  //!< The pool knows missingSrs, but they are not attached
        LocalStorage,     //!< Can't be solved
        Unknown           //!< Can't be solved
    };

    QString group;
    QString title;
    Problem problem = None;
    QString text; //!< What is wrong

    QPointer<XenConnection> connection; //!< Of the objects below
    QString applianceRef;
    QStringList vmRefs;
    QStringList vmUuids;
    bool hardShutdown = false;
    QList<DrMissingSr> missingSrs;

    bool IsProblem() const { return this->problem != None && this->problem != WillBeReplaced; }
    bool IsFixable() const { return this->IsProblem() && this->problem != LocalStorage && this->problem != Unknown; }
};

//! Checks whether the selected vApps and VMs can be recovered
class XENLIB_EXPORT DrPrecheckAction : public AsyncOperation
{
    public:
        DrPrecheckAction(XenConnection* connection, DrWizardType type, const QList<DrPoolMetadata>& selection, QObject* parent = nullptr);

        QList<DrCheckResult> GetResults() const { return this->m_results; }

    protected:
        void run() override;

    private:
        void checkSourcePools();
        void checkExisting();
        void checkStorage();
        DrCheckResult checkObjectStorage(const DrDatabase& database, const DrObject& object) const;
        void add(DrCheckResult result, const QString& group);

        const DrWizardType m_type;
        const QList<DrPoolMetadata> m_selection;
        QList<DrCheckResult> m_results;
};

#endif // DRPRECHECKACTION_H
