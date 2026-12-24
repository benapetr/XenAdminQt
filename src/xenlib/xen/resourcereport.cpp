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

#include "resourcereport.h"
#include "host.h"
#include "network.h"
#include "network/connection.h"
#include "pbd.h"
#include "pci.h"
#include "pgpu.h"
#include "pif.h"
#include "pool.h"
#include "sr.h"
#include "vbd.h"
#include "vdi.h"
#include "vif.h"
#include "vm.h"
#include "vmguestmetrics.h"
#include "vmmetrics.h"
#include "../utils/misc.h"
#include "../utils/xlsxwriter.h"
#include "../xencache.h"
#include <QHostAddress>
#include <algorithm>
#include <cmath>

namespace
{
    const QString kNone = QStringLiteral("-");

    template <typename T>
    QList<QSharedPointer<T>> sorted(XenConnection* connection, XenObjectType type)
    {
        QList<QSharedPointer<T>> objects;
        for (const QSharedPointer<T>& object : connection->GetCache()->GetAll<T>(type))
        {
            if (object && object->IsValid())
                objects.append(object);
        }
        std::sort(objects.begin(), objects.end(), [](const QSharedPointer<T>& a, const QSharedPointer<T>& b)
        {
            const int order = Misc::NaturalCompare(a->GetName(), b->GetName());
            return order != 0 ? order < 0 : a->OpaqueRef() < b->OpaqueRef();
        });
        return objects;
    }

    QString orNone(const QString& text)
    {
        return text.isEmpty() ? kNone : text;
    }

    QString number(double value)
    {
        return std::isnan(value) || value == 0 ? kNone : QString::number(value);
    }
}

ResourceReport::ResourceReport(XenConnection* connection, const MetricSource& metrics, bool showHiddenObjects)
    : m_connection(connection), m_metrics(metrics), m_showHiddenObjects(showHiddenObjects)
{
}

bool ResourceReport::Collect(const ProgressCallback& progress)
{
    this->m_tables.clear();
    if (const QSharedPointer<Pool> pool = this->m_connection->GetCache()->GetPoolOfOne())
    {
        this->m_poolName = pool->GetName();
        this->m_poolUuid = pool->GetUUID();
    }
    if (this->m_poolName.isEmpty())
        this->m_poolName = this->m_connection->GetName();

    using Compose = Table (ResourceReport::*)() const;
    const QList<Compose> tables{&ResourceReport::servers, &ResourceReport::networks, &ResourceReport::storage,
                                &ResourceReport::virtualDisks, &ResourceReport::virtualMachines, &ResourceReport::gpus};
    for (int i = 0; i < tables.size(); ++i)
    {
        if (progress && !progress(100 * i / tables.size()))
            return false;
        this->m_tables.append((this->*tables.at(i))());
    }
    return !progress || progress(100);
}

QString ResourceReport::cpuUsage(const QString& type, const QString& uuid, qint64 count) const
{
    double sum = 0;
    for (qint64 i = 0; i < count; ++i)
        sum += this->m_metrics(type, uuid, QStringLiteral("cpu%1").arg(i));
    if (count <= 0 || std::isnan(sum))
        return kNone;
    const QString percent = QString::number(sum * 100 / count, 'f', 0);
    return count == 1 ? tr("%1% of 1 CPU").arg(percent) : tr("%1% of %2 CPUs").arg(percent).arg(count);
}

QString ResourceReport::memoryUsage(double used, double total)
{
    if (std::isnan(used) || std::isnan(total) || total <= 0)
        return kNone;
    return tr("%1% of %2").arg(QString::number(used / total * 100, 'f', 0), Misc::FormatSize(static_cast<qint64>(total)));
}

QString ResourceReport::storageSize(const SR& sr)
{
    const qint64 size = sr.PhysicalSize();
    const qint64 used = sr.PhysicalUtilisation();
    const int percent = size > 0 ? static_cast<int>(100.0 * used / size) : 0;
    return tr("%1% (%2) used of %3 total (%4 allocated)").arg(QString::number(percent), Misc::FormatSize(used), Misc::FormatSize(size),
                                                              Misc::FormatSize(sr.VirtualAllocation()));
}

ResourceReport::Table ResourceReport::servers() const
{
    Table table;
    table.Title = tr("Servers");
    table.Headers = QStringList{tr("Name"), tr("UUID"), tr("Pool coordinator"), tr("Address"), tr("CPU Usage"), tr("Used Memory"),
                                tr("Network (avg / max KBs)"), tr("Disk"), tr("Uptime"), tr("Description")};
    for (const QSharedPointer<Host>& host : sorted<Host>(this->m_connection, XenObjectType::Host))
    {
        const QString uuid = host->GetUUID();
        auto metric = [this, &uuid](const QString& name) { return this->m_metrics("host", uuid, name); };

        double sum = 0;
        double max = 0;
        int nics = 0;
        for (const QString& ref : host->GetPIFRefs())
        {
            const QSharedPointer<PIF> pif = this->m_connection->GetCache()->ResolveObject<PIF>(ref);
            if (!pif || !pif->IsPhysical())
                continue;
            // C# reads vbd_*_tx here, which doesn't exist, and so leaves out what is sent
            const double value = metric(QStringLiteral("pif_%1_rx").arg(pif->GetDevice())) + metric(QStringLiteral("pif_%1_tx").arg(pif->GetDevice()));
            sum += value;
            max = std::max(max, value);
            ++nics;
        }

        QStringList disks;
        for (const QSharedPointer<PBD>& pbd : host->GetPBDs())
        {
            const QSharedPointer<SR> sr = pbd ? this->m_connection->GetCache()->ResolveObject<SR>(pbd->GetSRRef()) : QSharedPointer<SR>();
            if (sr && sr->IsLocal() && sr->GetType().compare("lvm", Qt::CaseInsensitive) == 0)
                disks.append(storageSize(*sr));
        }

        const double total = metric("memory_total_kib") * 1024;
        table.Rows.append({host->GetName(), uuid, host->IsMaster() ? tr("Yes") : tr("No"), host->GetAddress(),
                           this->cpuUsage("host", uuid, host->GetCPUCount()), memoryUsage(total - metric("memory_free_kib") * 1024, total),
                           nics == 0 || std::isnan(sum) ? kNone : QString::number(sum / 1024 / nics, 'f', 0) + "/" + QString::number(max / 1024, 'f', 0),
                           orNone(disks.join("; ")), orNone(Misc::FormatUptime(host->GetUptime())), host->GetDescription()});
    }
    return table;
}

ResourceReport::Table ResourceReport::networks() const
{
    Table table;
    table.Title = tr("Networks");
    // C# finds out the type too, but doesn't write it
    table.Headers = QStringList{tr("Name"), tr("Type"), tr("Link Status"), tr("MAC"), tr("MTU"), tr("VLAN"), tr("Location")};
    table.NumericColumns = {4, 5};
    const QList<QSharedPointer<Host>> hosts = sorted<Host>(this->m_connection, XenObjectType::Host);
    for (const QSharedPointer<Network>& network : sorted<Network>(this->m_connection, XenObjectType::Network))
    {
        if (network->IsGuestInstallerNetwork() && !this->m_showHiddenObjects)
            continue;

        QList<QSharedPointer<PIF>> pifs;
        for (const QSharedPointer<PIF>& pif : network->GetPIFs())
        {
            if (pif && pif->IsValid())
                pifs.append(pif);
        }
        QString type = kNone;
        if (network->IsBond())
            type = tr("Bonded network");
        else if (std::any_of(pifs.begin(), pifs.end(), [](const QSharedPointer<PIF>& pif) { return pif->GetVLAN() >= 0; }))
            type = tr("External network");
        else if (pifs.isEmpty())
            type = tr("Single-server private network");
        else if (pifs.first()->IsPhysical())
            type = tr("Built-in network");
        else if (pifs.first()->IsTunnelAccessPIF())
            type = tr("Cross-server private network");

        QStringList location;
        for (const QSharedPointer<Host>& host : hosts)
        {
            if (network->GetPIFRefs().isEmpty() ||
                std::any_of(pifs.begin(), pifs.end(), [&host](const QSharedPointer<PIF>& pif) { return pif->GetHostRef() == host->OpaqueRef(); }))
                location.append(host->GetName() + ":" + host->GetUUID());
        }

        table.Rows.append({network->GetName(), type, network->GetLinkStatusString(), pifs.isEmpty() ? kNone : orNone(pifs.first()->GetMAC()),
                           QString::number(network->GetMTU()),
                           pifs.isEmpty() || pifs.first()->GetVLAN() < 0 ? kNone : QString::number(pifs.first()->GetVLAN()), orNone(location.join("; "))});
    }
    return table;
}

ResourceReport::Table ResourceReport::storage() const
{
    Table table;
    table.Title = tr("Storage");
    table.Headers = QStringList{tr("Name"), tr("UUID"), tr("Type"), tr("Size"), tr("Location"), tr("Description")};
    for (const QSharedPointer<SR>& sr : sorted<SR>(this->m_connection, XenObjectType::SR))
    {
        // Each setting as the first server has it
        QStringList location;
        QSet<QString> found;
        for (const QSharedPointer<PBD>& pbd : sr->GetPBDs())
        {
            const QVariantMap config = pbd ? pbd->DeviceConfig() : QVariantMap();
            for (const QString& key : {QStringLiteral("location"), QStringLiteral("device"), QStringLiteral("SCSIid"),
                                       QStringLiteral("targetIQN"), QStringLiteral("server")})
            {
                if (!config.contains(key) || found.contains(key))
                    continue;
                found.insert(key);
                location.append(key + ":" + config.value(key).toString() + (key == "server" ? config.value("serverpath").toString() : QString()));
            }
        }
        table.Rows.append({sr->GetName(), sr->GetUUID(), sr->GetType(), storageSize(*sr), orNone(location.join("; ")), sr->GetDescription()});
    }
    return table;
}

ResourceReport::Table ResourceReport::virtualDisks() const
{
    Table table;
    table.Title = tr("Virtual Disks");
    table.Headers = QStringList{tr("Name"), tr("UUID"), tr("Type"), tr("Size"), tr("Location"), tr("Description")};
    for (const QSharedPointer<VDI>& vdi : sorted<VDI>(this->m_connection, XenObjectType::VDI))
    {
        const QSharedPointer<SR> sr = this->m_connection->GetCache()->ResolveObject<SR>(vdi->SRRef());
        table.Rows.append({vdi->GetName(), vdi->GetUUID(), vdi->GetType(), vdi->IsSnapshot() ? QString() : Misc::FormatSize(vdi->VirtualSize()),
                           sr ? sr->GetName() : kNone, vdi->GetDescription()});
    }
    return table;
}

ResourceReport::Table ResourceReport::virtualMachines() const
{
    Table table;
    table.Title = tr("VMs");
    table.Headers = QStringList{tr("Name"), tr("Power state"), tr("UUID"), tr("Running on"), tr("Address"), tr("MAC"), tr("NIC"), tr("Used Memory"),
                                tr("Operating System"), tr("Disk"), tr("Template"), tr("CPU Usage"), tr("Uptime"), tr("Description")};
    table.NumericColumns = {6};
    XenCache* cache = this->m_connection->GetCache();
    for (const QSharedPointer<VM>& vm : sorted<VM>(this->m_connection, XenObjectType::VM))
    {
        if (!vm->IsRealVM())
            continue;

        const QSharedPointer<VMGuestMetrics> guest = cache->ResolveObject<VMGuestMetrics>(vm->GetGuestMetricsRef());
        const QVariantMap guestNetworks = guest ? guest->GetNetworks() : QVariantMap();
        QStringList addresses;
        QStringList macs;
        for (const QSharedPointer<VIF>& vif : vm->GetVIFs())
        {
            if (!vif)
                continue;
            macs.append(vif->GetMAC());
            for (auto it = guestNetworks.begin(); it != guestNetworks.end(); ++it)
            {
                const QHostAddress address(it.value().toString());
                if (it.key().startsWith(vif->GetDevice() + "/ip") && !address.isNull() && !addresses.contains(address.toString()))
                    addresses.append(address.toString());
            }
        }

        QStringList disks;
        for (const QSharedPointer<VBD>& vbd : vm->GetVBDs())
        {
            const QSharedPointer<VDI> vdi = vbd && !vbd->IsCD() && !vbd->IsFloppyDrive() && vbd->IsBootable()
                                                ? cache->ResolveObject<VDI>(vbd->GetVDIRef()) : QSharedPointer<VDI>();
            if (vdi)
                disks.append(vdi->GetName() + ":" + Misc::FormatSize(vdi->VirtualSize()));
        }

        const QString uuid = vm->GetUUID();
        const QSharedPointer<Host> host = cache->ResolveObject<Host>(vm->GetResidentOnRef());
        const QSharedPointer<VMMetrics> metrics = vm->GetMetrics();
        const double total = this->m_metrics("vm", uuid, "memory");
        const double free = this->m_metrics("vm", uuid, "memory_internal_free") * 1024;
        table.Rows.append({vm->GetName(), vm->GetPowerState(), uuid, host ? host->GetName() : kNone, orNone(addresses.join(", ")),
                           orNone(macs.join(" ")), QString::number(vm->GetVIFRefs().size()), memoryUsage(total - free, total), vm->GetOSName(),
                           orNone(disks.join("; ")), orNone(vm->GetOtherConfig().value("base_template_name").toString()),
                           this->cpuUsage("vm", uuid, metrics ? metrics->GetVCPUsNumber() : 0),
                           orNone(Misc::FormatUptime(vm->GetUptime())), vm->GetDescription()});
    }
    return table;
}

ResourceReport::Table ResourceReport::gpus() const
{
    Table table;
    table.Title = tr("GPU");
    table.Headers = QStringList{tr("Name"), tr("UUID"), tr("PCI Bus Path"), tr("Server"), tr("Used Memory"), tr("Power usage (W)"),
                                tr("Temperature (°C)"), tr("Computer Utilization (%)")};
    table.NumericColumns = {5, 6, 7};
    for (const QSharedPointer<PGPU>& gpu : sorted<PGPU>(this->m_connection, XenObjectType::PGPU))
    {
        const QSharedPointer<Host> host = gpu->GetHost();
        const QSharedPointer<PCI> pci = gpu->GetPCI();
        if (!host)
            continue;

        const QString address = pci ? pci->PciId() : QString();
        const QString suffix = "_" + QString(address).replace(':', '/');
        auto metric = [&](const QString& name) { return pci ? this->m_metrics("host", host->GetUUID(), name + suffix) : std::nan(""); };
        const double used = metric("gpu_memory_used");
        table.Rows.append({gpu->GetName(), gpu->GetUUID(), orNone(address), host->GetName(), memoryUsage(used, used + metric("gpu_memory_free")),
                           number(metric("gpu_power_usage")), number(metric("gpu_temperature")), number(metric("gpu_utilisation_computer"))});
    }
    return table;
}

QByteArray ResourceReport::ToCsv() const
{
    auto line = [](const QStringList& values)
    {
        QStringList fields;
        for (QString value : values)
        {
            if (value.contains('"') || value.contains(',') || value.contains('\n') || value.contains('\r'))
                value = '"' + value.replace("\"", "\"\"") + '"';
            fields.append(value);
        }
        return fields.join(',').toUtf8() + '\n';
    };

    QByteArray csv = line({tr("Pool") + ":" + this->m_poolName}) + line({tr("UUID") + ":" + this->m_poolUuid});
    for (const Table& table : this->m_tables)
    {
        csv += '\n' + line({table.Title}) + line(table.Headers);
        for (const QStringList& row : table.Rows)
            csv += line(row);
    }
    return csv;
}

QByteArray ResourceReport::ToXlsx() const
{
    XlsxWriter writer;
    writer.AddSheet({tr("Pool"), {{tr("Name"), tr("UUID")}, {this->m_poolName, this->m_poolUuid}}, {}});
    for (const Table& table : this->m_tables)
        writer.AddSheet({table.Title, QList<QStringList>{table.Headers} + table.Rows, table.NumericColumns});
    return writer.ToByteArray();
}
