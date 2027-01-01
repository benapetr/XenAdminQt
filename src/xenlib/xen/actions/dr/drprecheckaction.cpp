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

#include "drprecheckaction.h"
#include "../../failure.h"
#include "../../pool.h"
#include "../../session.h"
#include "../../sr.h"
#include "../../vm.h"
#include "../../vmappliance.h"
#include "../../network/connection.h"
#include "../../network/connectionsmanager.h"
#include "../../../xencache.h"

namespace
{
    template <typename T> QSharedPointer<T> findByUuid(XenConnection* connection, XenObjectType type, const QString& uuid)
    {
        for (const QSharedPointer<T>& object : connection->GetCache()->GetAll<T>(type))
        {
            if (object && object->GetUUID() == uuid)
                return object;
        }
        return QSharedPointer<T>();
    }

    bool isRunning(const QSharedPointer<VM>& vm)
    {
        return vm->GetPowerState() != "Halted";
    }

    QString poolName(XenConnection* connection)
    {
        const QSharedPointer<Pool> pool = connection->GetCache()->GetPoolOfOne();
        return pool ? pool->GetName() : connection->GetName();
    }
}

DrPrecheckAction::DrPrecheckAction(XenConnection* connection, DrWizardType type, const QList<DrPoolMetadata>& selection, QObject* parent)
    : AsyncOperation(connection, tr("Running pre-checks"), tr("Running pre-checks..."), true, parent), m_type(type), m_selection(selection)
{
}

void DrPrecheckAction::add(DrCheckResult result, const QString& group)
{
    result.group = group;
    this->m_results.append(result);
}

void DrPrecheckAction::run()
{
    if (this->m_type == DrWizardType::DryRun)
    {
        const QSharedPointer<Pool> pool = this->GetConnection()->GetCache()->GetPoolOfOne();
        DrCheckResult result;
        result.title = tr("HA on pool %1").arg(poolName(this->GetConnection()));
        result.connection = this->GetConnection();
        if (pool && pool->HAEnabled())
        {
            result.problem = DrCheckResult::HaEnabled;
            result.text = tr("Enabled");
        }
        this->add(result, tr("Checking HA status"));
    } else
    {
        this->checkSourcePools();
    }
    this->checkExisting();
    this->checkStorage();
}

void DrPrecheckAction::checkSourcePools()
{
    // The same VM must not run at both sites, as far as we know
    for (const DrPoolMetadata& metadata : this->m_selection)
    {
        XenConnection* source = nullptr;
        for (XenConnection* connection : Xen::ConnectionsManager::instance()->GetAllConnections())
        {
            const QSharedPointer<Pool> pool = connection->IsConnected() ? connection->GetCache()->GetPoolOfOne() : QSharedPointer<Pool>();
            if (pool && pool->GetUUID() == metadata.poolUuid)
                source = connection;
        }
        if (!source)
            continue;

        for (const DrObject& object : metadata.GetRecoverables())
        {
            DrCheckResult result;
            result.title = object.GetTitle();
            result.connection = source;
            if (object.isAppliance)
            {
                const QSharedPointer<VMAppliance> appliance = findByUuid<VMAppliance>(source, XenObjectType::VMAppliance, object.uuid);
                if (appliance && appliance->IsRunning())
                    result.applianceRef = appliance->OpaqueRef();
            } else
            {
                const QSharedPointer<VM> vm = findByUuid<VM>(source, XenObjectType::VM, object.uuid);
                if (vm && isRunning(vm))
                    result.vmRefs.append(vm->OpaqueRef());
            }
            if (!result.applianceRef.isEmpty() || !result.vmRefs.isEmpty())
            {
                result.problem = DrCheckResult::Running;
                result.text = tr("Is running on pool '%1'").arg(poolName(source));
            }
            this->add(result, tr("Checking power state in source pools"));
        }
    }
}

void DrPrecheckAction::checkExisting()
{
    XenConnection* connection = this->GetConnection();
    const QString pool = poolName(connection);
    for (const DrPoolMetadata& metadata : this->m_selection)
    {
        for (const DrObject& object : metadata.GetRecoverables())
        {
            DrCheckResult result;
            result.title = object.GetTitle();
            result.connection = connection;

            QStringList newerRefs, newerUuids, runningRefs;
            bool exists = false;
            for (const DrObject& toRecover : object.isAppliance ? metadata.GetApplianceVMs(object) : QList<DrObject>{object})
            {
                const QSharedPointer<VM> vm = findByUuid<VM>(connection, XenObjectType::VM, toRecover.uuid);
                if (!vm)
                    continue;
                exists = true;
                if (vm->GetData().value("version").toLongLong() >= toRecover.version)
                {
                    newerRefs.append(vm->OpaqueRef());
                    newerUuids.append(vm->GetUUID());
                }
                if (isRunning(vm))
                    runningRefs.append(vm->OpaqueRef());
            }
            const QSharedPointer<VMAppliance> appliance = object.isAppliance
                ? findByUuid<VMAppliance>(connection, XenObjectType::VMAppliance, object.uuid) : QSharedPointer<VMAppliance>();

            if (!newerRefs.isEmpty())
            {
                result.problem = DrCheckResult::NewerExists;
                result.vmRefs = newerRefs;
                result.vmUuids = newerUuids;
                result.text = (object.isAppliance ? tr("Newer versions of its VMs already exist on pool %1") : tr("Newer version already exists on pool %1")).arg(pool);
            } else if ((appliance && appliance->IsRunning()) || !runningRefs.isEmpty())
            {
                // They are going to be replaced, so there is no use in a clean shutdown
                result.problem = DrCheckResult::Running;
                result.hardShutdown = true;
                if (appliance && appliance->IsRunning())
                    result.applianceRef = appliance->OpaqueRef();
                result.vmRefs = runningRefs;
                result.text = tr("Is running on pool '%1'").arg(pool);
            } else if (appliance || exists)
            {
                result.problem = DrCheckResult::WillBeReplaced;
                result.text = (this->m_type == DrWizardType::DryRun
                    ? tr("Already exists on pool %1. It will be replaced, and then deleted at the end of the test.")
                    : tr("Already exists on pool %1. It will be replaced.")).arg(pool);
            }
            this->add(result, tr("Checking for existing vApps and VMs in '%1'").arg(pool));
        }
    }
}

DrCheckResult DrPrecheckAction::checkObjectStorage(const DrDatabase& database, const DrObject& object) const
{
    DrCheckResult result;
    result.title = object.GetTitle();
    result.connection = this->GetConnection();
    try
    {
        database.AssertCanBeRecovered(object);
        return result;
    } catch (const Failure& failure)
    {
        result.problem = DrCheckResult::Unknown;
        result.text = failure.message();
        if (failure.errorDescription().value(0) != Failure::VM_REQUIRES_SR)
            return result;
    }

    // The error has one SR, which is of the other pool or, if it only isn't attached, of this one. So ask for them all.
    QList<DrMissingSr> detached, onFibreChannel, others;
    for (const QVariantMap& record : database.GetMissingSRs(object))
    {
        DrMissingSr sr{record.value("uuid").toString(), record.value("name_label").toString(), record.value("type").toString(), {}};
        if (!record.value("shared").toBool())
        {
            result.problem = DrCheckResult::LocalStorage;
            result.text = tr("Uses local storage '%1'").arg(sr.name);
            return result;
        }
        if (findByUuid<SR>(this->GetConnection(), XenObjectType::SR, sr.uuid))
        {
            detached.append(sr);
            continue;
        }
        if (sr.type == "lvmohba")
            sr.deviceConfig = database.GetDeviceConfig(record);
        (sr.deviceConfig.isEmpty() ? others : onFibreChannel).append(sr);
    }

    if (!detached.isEmpty())
    {
        result.problem = DrCheckResult::StorageDetached;
        result.missingSrs = detached;
        QStringList names;
        for (const DrMissingSr& sr : detached)
            names.append(QString("'%1'").arg(sr.name));
        result.text = tr("Not attached: %1").arg(names.join(", "));
    } else if (!onFibreChannel.isEmpty() || !others.isEmpty())
    {
        // Those that need the user's help come one at a time, after the check has been repeated
        result.problem = DrCheckResult::StorageMissing;
        result.missingSrs = onFibreChannel.isEmpty() ? QList<DrMissingSr>{others.first()} : onFibreChannel;
        result.text = result.missingSrs.size() == 1 ? tr("Missing SR '%1'").arg(result.missingSrs.first().name)
                                                    : tr("Missing %1 SRs").arg(result.missingSrs.size());
    }
    return result;
}

void DrPrecheckAction::checkStorage()
{
    const QString group = tr("Checking storage availability in '%1'").arg(poolName(this->GetConnection()));
    for (int i = 0; i < this->m_selection.size(); ++i)
    {
        const DrPoolMetadata& metadata = this->m_selection.at(i);
        const QList<DrObject> objects = metadata.GetRecoverables();
        this->SetPercentComplete(i * 100 / this->m_selection.size());
        this->checkCancelled();
        try
        {
            const DrDatabase database(this->GetSession(), metadata.vdiRef);
            for (const DrObject& object : objects)
            {
                this->checkCancelled();
                this->SetDescription(tr("Checking %1").arg(object.GetTitle()));
                this->add(this->checkObjectStorage(database, object), group);
            }
        } catch (const Failure& failure)
        {
            DrCheckResult result;
            result.title = tr("VM configuration data on SR '%1'").arg(metadata.srName);
            result.problem = DrCheckResult::Unknown;
            result.text = failure.message();
            this->add(result, group);
        }
    }
}
