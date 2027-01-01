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

#include "drdatabase.h"
#include "../../api.h"
#include "../../session.h"
#include "../../xenapi/xenapi_VDI.h"
#include <QCoreApplication>
#include <QDebug>
#include <stdexcept>

QString DrObject::GetTitle() const
{
    return (this->isAppliance ? QCoreApplication::translate("DrObject", "vApp '%1'") : QCoreApplication::translate("DrObject", "VM '%1'")).arg(this->name);
}

QList<DrObject> DrPoolMetadata::GetApplianceVMs(const DrObject& appliance) const
{
    QList<DrObject> result;
    for (const DrObject& vm : this->vms)
    {
        if (appliance.vmRefs.contains(vm.ref))
            result.append(vm);
    }
    return result;
}

QList<DrObject> DrPoolMetadata::GetSingleVMs() const
{
    QList<DrObject> result;
    for (const DrObject& vm : this->vms)
    {
        bool single = true;
        for (const DrObject& appliance : this->appliances)
            single = single && !appliance.vmRefs.contains(vm.ref);
        if (single)
            result.append(vm);
    }
    return result;
}

QList<DrObject> DrPoolMetadata::GetRecoverables() const
{
    return this->appliances + this->GetSingleVMs();
}

DrDatabase::DrDatabase(XenAPI::Session* session, const QString& vdiRef)
    : m_session(session), m_databaseSession(XenAPI::VDI::open_database(session, vdiRef))
{
    if (this->m_databaseSession.isEmpty())
        throw std::runtime_error(QCoreApplication::translate("DrDatabase", "The server could not open the VM configuration data.").toStdString());
}

DrDatabase::~DrDatabase()
{
    try
    {
        this->call("session.logout");
    } catch (const std::exception& e)
    {
        qWarning() << "DrDatabase: could not close the database:" << e.what();
    }
}

QVariant DrDatabase::call(const QString& method, const QVariantList& params) const
{
    XenRpcAPI api(this->m_session);
    const QByteArray request = api.BuildJsonRpcCall(method, QVariantList{this->m_databaseSession} + params);
    return api.ParseJsonRpcResponse(this->m_session->SendApiRequest(request));
}

QVariant DrDatabase::callFor(const DrObject& object, const QString& method, const QString& prefix, const QVariantList& more) const
{
    // All of these take the session of the pool that recovers, besides that of the database
    const QString type = object.isAppliance ? "VM_appliance." : "VM.";
    return this->call(prefix + type + method, QVariantList{object.ref, this->m_session->GetSessionID()} + more);
}

void DrDatabase::Read(DrPoolMetadata& metadata) const
{
    const QVariantMap pools = this->call("pool.get_all_records").toMap();
    if (!pools.isEmpty())
    {
        const QVariantMap pool = pools.first().toMap();
        metadata.poolUuid = pool.value("uuid").toString();
        metadata.poolName = pool.value("name_label").toString();
        if (metadata.poolName.isEmpty()) // A standalone server
            metadata.poolName = this->call("host.get_name_label", {pool.value("master")}).toString();
    }

    metadata.appliances.clear();
    const QVariantMap appliances = this->call("VM_appliance.get_all_records").toMap();
    for (auto it = appliances.constBegin(); it != appliances.constEnd(); ++it)
    {
        const QVariantMap record = it.value().toMap();
        DrObject appliance;
        appliance.isAppliance = true;
        appliance.ref = it.key();
        appliance.uuid = record.value("uuid").toString();
        appliance.name = record.value("name_label").toString();
        appliance.vmRefs = record.value("VMs").toStringList();
        metadata.appliances.append(appliance);
    }

    metadata.vms.clear();
    const QVariantMap vms = this->call("VM.get_all_records").toMap();
    for (auto it = vms.constBegin(); it != vms.constEnd(); ++it)
    {
        // C# VM.IsRealVm
        const QVariantMap record = it.value().toMap();
        if (record.value("is_a_template").toBool() || record.value("is_a_snapshot").toBool() || record.value("is_control_domain").toBool())
            continue;
        DrObject vm;
        vm.ref = it.key();
        vm.uuid = record.value("uuid").toString();
        vm.name = record.value("name_label").toString();
        vm.version = record.value("version").toLongLong();
        metadata.vms.append(vm);
    }
}

QList<QVariantMap> DrDatabase::GetMissingSRs(const DrObject& object) const
{
    QList<QVariantMap> result;
    const QStringList srs = this->callFor(object, "get_SRs_required_for_recovery").toStringList();
    for (const QString& ref : srs)
        result.append(this->call("SR.get_record", {ref}).toMap());
    return result;
}

QVariantMap DrDatabase::GetDeviceConfig(const QVariantMap& srRecord) const
{
    const QStringList pbds = srRecord.value("PBDs").toStringList();
    return pbds.isEmpty() ? QVariantMap() : this->call("PBD.get_device_config", {pbds.first()}).toMap();
}

void DrDatabase::AssertCanBeRecovered(const DrObject& object) const
{
    this->callFor(object, "assert_can_be_recovered");
}

QString DrDatabase::Recover(const DrObject& object) const
{
    // An older version that the pool has is replaced, and a vApp keeps its uuid
    return this->callFor(object, "recover", "Async.", {true}).toString();
}
