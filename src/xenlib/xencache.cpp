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

#include "xencache.h"
#include "xenlib.h"
#include "xen/network.h"
#include "xen/network/connection.h"
#include "xen/bond.h"
#include "xen/certificate.h"
#include "xen/console.h"
#include "xen/gpugroup.h"
#include "xen/host.h"
#include "xen/hostcpu.h"
#include "xen/hostmetrics.h"
#include "xen/vmguestmetrics.h"
#include "xen/vmmetrics.h"
#include "xen/vtpm.h"
#include "xen/blob.h"
#include "xen/cluster.h"
#include "xen/clusterhost.h"
#include "xen/feature.h"
#include "xen/hostcrashdump.h"
#include "xen/hostpatch.h"
#include "xen/poolpatch.h"
#include "xen/poolupdate.h"
#include "xen/pusb.h"
#include "xen/sm.h"
#include "xen/usbgroup.h"
#include "xen/user.h"
#include "xen/vmappliance.h"
#include "xen/vmpp.h"
#include "xen/vmss.h"
#include "xen/vusb.h"
#include "xen/message.h"
#include "xen/network_sriov.h"
#include "xen/folder.h"
#include "xen/pbd.h"
#include "xen/pci.h"
#include "xen/pgpu.h"
#include "xen/pif.h"
#include "xen/pifmetrics.h"
#include "xen/pool.h"
#include "xen/role.h"
#include "xen/subject.h"
#include "xen/sr.h"
#include "xen/task.h"
#include "xen/tunnel.h"
#include "xen/vbd.h"
#include "xen/vbdmetrics.h"
#include "xen/vdi.h"
#include "xen/vgpu.h"
#include "xen/vgputype.h"
#include "xen/vif.h"
#include "xen/vlan.h"
#include "xen/vm.h"
#include <QDebug>
#include <QMutexLocker>

namespace XenLib
{
    void RegisterMetaTypes()
    {
        qRegisterMetaType<XenObjectType>("XenObjectType");
    }
}

XenCache *XenCache::GetDummy()
{
    static XenCache* dummyCache = new XenCache(nullptr); // Asked for on any thread
    return dummyCache;
}

XenCache::XenCache(XenConnection* connection) : QObject(connection)
{
    this->m_connection = connection;
}

XenCache::~XenCache()
{
    this->Clear();
}

QString XenCache::TypeToCacheString(XenObjectType type)
{
    return XenObject::TypeToString(type).toLower();
}

QVariantMap XenCache::ResolveObjectData(const QString& type, const QString& ref) const
{
    if (ref.isEmpty())
    {
        return QVariantMap();
    }

    QMutexLocker locker(&this->m_mutex);

    XenObjectType normalizedType = XenObject::TypeFromString(type);
    if (normalizedType == XenObjectType::Null)
        return QVariantMap();

    if (!this->m_cache.contains(normalizedType))
    {
        return QVariantMap();
    }

    const QMap<QString, QVariantMap>& typeCache = this->m_cache[normalizedType];
    if (!typeCache.contains(ref))
    {
        return QVariantMap();
    }

    return typeCache[ref];
}

QVariantMap XenCache::ResolveObjectData(XenObjectType type, const QString& ref) const
{
    if (ref.isEmpty() || type == XenObjectType::Null)
        return QVariantMap();

    QMutexLocker locker(&this->m_mutex);

    if (!this->m_cache.contains(type))
        return QVariantMap();

    const QMap<QString, QVariantMap>& typeCache = this->m_cache[type];
    if (!typeCache.contains(ref))
        return QVariantMap();

    return typeCache[ref];
}

QSharedPointer<XenObject> XenCache::ResolveObject(const QString& type, const QString& ref)
{
    if (ref.isEmpty())
        return QSharedPointer<XenObject>();

    XenObjectType normalizedType = XenObject::TypeFromString(type);
    if (normalizedType == XenObjectType::Null)
        return QSharedPointer<XenObject>();

    QMutexLocker locker(&this->m_mutex);

    if (this->m_objects.contains(normalizedType))
    {
        auto it = this->m_objects[normalizedType].find(ref);
        if (it != this->m_objects[normalizedType].end())
        {
            return it.value();
        }
    }

    if (!this->m_cache.contains(normalizedType) || !this->m_cache[normalizedType].contains(ref))
        return QSharedPointer<XenObject>();

    QSharedPointer<XenObject> created = this->createObjectForType(normalizedType, ref);
    if (!created)
        return QSharedPointer<XenObject>();

    if (!this->m_objects.contains(normalizedType))
    {
        this->m_objects[normalizedType] = QMap<QString, QSharedPointer<XenObject>>();
    }
    this->m_objects[normalizedType].insert(ref, created);
    return created;
}

QSharedPointer<XenObject> XenCache::ResolveObject(XenObjectType type, const QString& ref)
{
    if (ref.isEmpty() || type == XenObjectType::Null)
        return QSharedPointer<XenObject>();

    QMutexLocker locker(&this->m_mutex);

    if (this->m_objects.contains(type))
    {
        auto it = this->m_objects[type].find(ref);
        if (it != this->m_objects[type].end())
            return it.value();
    }

    if (!this->m_cache.contains(type) || !this->m_cache[type].contains(ref))
        return QSharedPointer<XenObject>();

    QSharedPointer<XenObject> created = this->createObjectForType(type, ref);
    if (!created)
        return QSharedPointer<XenObject>();

    if (!this->m_objects.contains(type))
        this->m_objects[type] = QMap<QString, QSharedPointer<XenObject>>();

    this->m_objects[type].insert(ref, created);
    return created;
}

// Note: don't work with m_objects in this because m_objects is dynamic cache of stuff
// that was looked up explicitly, while m_cache contains everything
bool XenCache::Contains(XenObjectType type, const QString &ref) const
{
    if (ref.isEmpty())
        return false;

    QMutexLocker locker(&this->m_mutex);

    if (type == XenObjectType::Null)
        return false;

    if (!this->m_cache.contains(type))
        return false;

    return this->m_cache[type].contains(ref);
}

QList<QVariantMap> XenCache::GetAllData(const QString& type) const
{
    return this->GetAllData(XenObject::TypeFromString(type));
}

QList<QVariantMap> XenCache::GetAllData(XenObjectType type) const
{
    QMutexLocker locker(&this->m_mutex);

    if (type == XenObjectType::Null)
        return QList<QVariantMap>();

    if (!this->m_cache.contains(type))
        return QList<QVariantMap>();

    return this->m_cache[type].values();
}

QList<QSharedPointer<XenObject>> XenCache::GetAll(const QString& type)
{
    return this->GetAll(XenObject::TypeFromString(type));
}

QList<QSharedPointer<XenObject> > XenCache::GetAll(XenObjectType type)
{
    QStringList refs = this->GetAllRefs(type);
    QList<QSharedPointer<XenObject>> objects;
    objects.reserve(refs.size());

    for (const QString& ref : refs)
    {
        QSharedPointer<XenObject> obj = this->ResolveObject(type, ref);
        if (obj)
            objects.append(obj);
    }

    return objects;
}

QStringList XenCache::GetAllRefs(XenObjectType type) const
{
    QMutexLocker locker(&this->m_mutex);

    if (type == XenObjectType::Null)
        return QStringList();

    if (!this->m_cache.contains(type))
        return QStringList();

    return this->m_cache[type].keys();
}

// C# Equivalent: connection.Cache.XenSearchableObjects
// C# Reference: Cache.cs lines 565-600 - only returns searchable objects
// Used by: SearchTabPage::populateTree() -> GroupAlg.cs GetGrouped()
//
// CRITICAL: Only returns object types that should appear in searches/trees.
// Does NOT return internal objects like: console, host_cpu, host_metrics,
// message, pbd, pif, vbd, vif, bond, vgpu, etc.
QList<QPair<XenObjectType, QString>> XenCache::GetXenSearchableObjects() const
{
    QMutexLocker locker(&this->m_mutex);

    QList<QPair<XenObjectType, QString>> allObjects;

    // C# XenSearchableObjects returns (in order):
    // 1. VMs (includes templates and snapshots)
    // 2. VM_appliances
    // 3. Hosts
    // 4. SRs
    // 5. Networks
    // 6. VDIs
    // 7. Folders
    // 8. DockerContainers
    // 9. Pools (only if visible)

    // Define searchable types matching C# Cache.XenSearchableObjects
    QList<XenObjectType> searchableTypes;
    searchableTypes << XenObjectType::VM
                    << XenObjectType::VMAppliance
                    << XenObjectType::Host
                    << XenObjectType::SR
                    << XenObjectType::Network
                    << XenObjectType::VDI
                    << XenObjectType::Folder
                    << XenObjectType::DockerContainer
                    << XenObjectType::Pool;

    // Iterate only searchable types
    for (XenObjectType type : searchableTypes)
    {
        if (!this->m_cache.contains(type))
            continue;

        const QMap<QString, QVariantMap>& objectsOfType = this->m_cache[type];
        const bool severalHosts = this->m_cache.value(XenObjectType::Host).size() > 1;

        // Iterate all objects of this type
        for (auto refIt = objectsOfType.constBegin(); refIt != objectsOfType.constEnd(); ++refIt)
        {
            const QString& ref = refIt.key();
            // Like Pool::IsVisible, which can't be asked while the cache is locked
            if (type == XenObjectType::Pool && !severalHosts && refIt.value().value("name_label").toString().isEmpty())
                continue;
            allObjects.append(qMakePair(type, ref));
        }
    }

    return allObjects;
}

void XenCache::Update(XenObjectType type, const QString &ref, const QVariantMap &data)
{
    if (ref.isEmpty())
    {
        qWarning() << "XenCache::update - Empty ref provided for type:" << XenObject::TypeToString(type);
        return;
    }

    if (type == XenObjectType::Null)
        return;

    bool refresh = false;
    {
        QMutexLocker locker(&this->m_mutex);

        if (!this->m_cache.contains(type))
            this->m_cache[type] = QMap<QString, QVariantMap>();

               // Ensure ref is in the data
        QVariantMap dataWithRef = data;
        if (!dataWithRef.contains("ref"))
            dataWithRef["ref"] = ref;

        this->m_cache[type][ref] = dataWithRef;
        refresh = this->m_objects.contains(type) && this->m_objects[type].contains(ref);
    }

    if (refresh)
        this->refreshObject(type, ref);

    QSharedPointer<XenObject> object = this->ResolveObject(type, ref);
    emit this->objectChanged(object);
    emit itemChanged(this->m_connection, type, ref);
}

void XenCache::UpdateBulk(XenObjectType type, const QVariantMap &allRecords)
{
    if (type == XenObjectType::Null)
        return;
    int updateCount = 0;
    QStringList refreshedRefs;

    {
        QMutexLocker locker(&this->m_mutex);

        if (!this->m_cache.contains(type))
            this->m_cache[type] = QMap<QString, QVariantMap>();

        // Iterate through all records and add to cache
        for (auto it = allRecords.constBegin(); it != allRecords.constEnd(); ++it)
        {
            QString ref = it.key();
            QVariantMap data = it.value().toMap();

            // Ensure ref is in the data
            if (!data.contains("ref"))
                data["ref"] = ref;

            this->m_cache[type][ref] = data;
            if (this->m_objects.contains(type) && this->m_objects[type].contains(ref))
                refreshedRefs.append(ref);
            updateCount++;
        }
    }

    for (const QString& ref : refreshedRefs)
        refreshObject(type, ref);

    qDebug() << "XenCache: Bulk update completed for" << XenObject::TypeToString(type)
             << "- added/updated" << updateCount << "objects";

    emit bulkUpdateComplete(type, updateCount);
}

void XenCache::Remove(XenObjectType type, const QString &ref)
{
    if (ref.isEmpty())
        return;

    if (type == XenObjectType::Null)
        return;

    QSharedPointer<XenObject> object = this->ResolveObject(type, ref);

    {
        QMutexLocker locker(&this->m_mutex);

        if (!this->m_cache.contains(type))
            return;

        this->m_cache[type].remove(ref);
    }

    this->evictObject(type, ref);
    emit this->objectRemoved(object);
    emit itemRemoved(this->m_connection, type, ref);
}

void XenCache::ClearType(XenObjectType type)
{
    if (type == XenObjectType::Null)
        return;

    int count = 0;
    QStringList refs;
    {
        QMutexLocker locker(&this->m_mutex);

        if (this->m_cache.contains(type))
        {
            count = this->m_cache[type].count();
            refs = this->m_cache[type].keys();
            this->m_cache.remove(type);
        }
    }

    for (const QString& ref : refs)
        this->evictObject(type, ref);

    if (count > 0)
    {
        qDebug() << "XenCache: Cleared" << count << XenCache::TypeToCacheString(type) << "objects from cache";
        emit cacheCleared(); // Could add a typeCleared signal if needed
    }
}

void XenCache::Clear()
{
    QList<QPair<XenObjectType, QString>> refs;
    {
        QMutexLocker locker(&this->m_mutex);
        for (auto typeIt = this->m_cache.constBegin(); typeIt != this->m_cache.constEnd(); ++typeIt)
        {
            const XenObjectType type = typeIt.key();
            const QMap<QString, QVariantMap>& records = typeIt.value();
            for (auto refIt = records.constBegin(); refIt != records.constEnd(); ++refIt)
                refs.append(qMakePair(type, refIt.key()));
        }
        this->m_cache.clear();
    }

    for (const auto& entry : refs)
        this->evictObject(entry.first, entry.second);

    qDebug() << "XenCache: Cache cleared";
    emit cacheCleared();
}

int XenCache::Count(XenObjectType type) const
{
    QMutexLocker locker(&this->m_mutex);
    if (type == XenObjectType::Null)
        return 0;

    if (!this->m_cache.contains(type))
        return 0;

    return this->m_cache[type].count();
}

bool XenCache::IsEmpty() const
{
    QMutexLocker locker(&this->m_mutex);
    return this->m_cache.isEmpty();
}

QStringList XenCache::GetKnownTypes() const
{
    // Return all types that createObjectForType() can instantiate
    // Keep alphabetically sorted to match createObjectForType() and normalizeType()
    return QStringList{
        XenCache::TypeToCacheString(XenObjectType::Bond),
        XenCache::TypeToCacheString(XenObjectType::Certificate),
        XenCache::TypeToCacheString(XenObjectType::Console),
        XenCache::TypeToCacheString(XenObjectType::Folder),
        XenCache::TypeToCacheString(XenObjectType::GPUGroup),
        XenCache::TypeToCacheString(XenObjectType::Host),
        XenCache::TypeToCacheString(XenObjectType::HostCPU),
        XenCache::TypeToCacheString(XenObjectType::HostMetrics),
        XenCache::TypeToCacheString(XenObjectType::Message),
        XenCache::TypeToCacheString(XenObjectType::Network),
        XenCache::TypeToCacheString(XenObjectType::NetworkSriov),
        XenCache::TypeToCacheString(XenObjectType::PBD),
        XenCache::TypeToCacheString(XenObjectType::PCI),
        XenCache::TypeToCacheString(XenObjectType::PGPU),
        XenCache::TypeToCacheString(XenObjectType::PIF),
        XenCache::TypeToCacheString(XenObjectType::PIFMetrics),
        XenCache::TypeToCacheString(XenObjectType::Pool),
        XenCache::TypeToCacheString(XenObjectType::Role),
        XenCache::TypeToCacheString(XenObjectType::SR),
        XenCache::TypeToCacheString(XenObjectType::Subject),
        XenCache::TypeToCacheString(XenObjectType::Task),
        XenCache::TypeToCacheString(XenObjectType::Tunnel),
        XenCache::TypeToCacheString(XenObjectType::VBD),
        XenCache::TypeToCacheString(XenObjectType::VBDMetrics),
        XenCache::TypeToCacheString(XenObjectType::VDI),
        XenCache::TypeToCacheString(XenObjectType::VGPU),
        XenCache::TypeToCacheString(XenObjectType::VGPUType),
        XenCache::TypeToCacheString(XenObjectType::VIF),
        XenCache::TypeToCacheString(XenObjectType::VLAN),
        XenCache::TypeToCacheString(XenObjectType::VM),
        XenCache::TypeToCacheString(XenObjectType::VMGuestMetrics),
        XenCache::TypeToCacheString(XenObjectType::VMMetrics),
        XenCache::TypeToCacheString(XenObjectType::VTPM),
        XenCache::TypeToCacheString(XenObjectType::Blob),
        XenCache::TypeToCacheString(XenObjectType::Cluster),
        XenCache::TypeToCacheString(XenObjectType::ClusterHost),
        XenCache::TypeToCacheString(XenObjectType::Feature),
        XenCache::TypeToCacheString(XenObjectType::HostCrashdump),
        XenCache::TypeToCacheString(XenObjectType::HostPatch),
        XenCache::TypeToCacheString(XenObjectType::PoolPatch),
        XenCache::TypeToCacheString(XenObjectType::PoolUpdate),
        XenCache::TypeToCacheString(XenObjectType::PUSB),
        XenCache::TypeToCacheString(XenObjectType::SM),
        XenCache::TypeToCacheString(XenObjectType::USBGroup),
        XenCache::TypeToCacheString(XenObjectType::User),
        XenCache::TypeToCacheString(XenObjectType::VMAppliance),
        XenCache::TypeToCacheString(XenObjectType::VMPP),
        XenCache::TypeToCacheString(XenObjectType::VMSS),
        XenCache::TypeToCacheString(XenObjectType::VUSB)
    };
}

QSharedPointer<XenObject> XenCache::createObjectForType(XenObjectType type, const QString& ref)
{
    if (!this->m_connection)
        return QSharedPointer<XenObject>();

    // Alphabetically sorted for easier maintenance
    if (type == XenObjectType::Bond)
        return QSharedPointer<XenObject>(new Bond(this->m_connection, ref));
    if (type == XenObjectType::Certificate)
        return QSharedPointer<XenObject>(new Certificate(this->m_connection, ref));
    if (type == XenObjectType::Console)
        return QSharedPointer<XenObject>(new Console(this->m_connection, ref));
    if (type == XenObjectType::Folder)
        return QSharedPointer<XenObject>(new Folder(this->m_connection, ref));
    if (type == XenObjectType::GPUGroup)
        return QSharedPointer<XenObject>(new GPUGroup(this->m_connection, ref));
    if (type == XenObjectType::Host)
        return QSharedPointer<XenObject>(new Host(this->m_connection, ref));
    if (type == XenObjectType::HostCPU)
        return QSharedPointer<XenObject>(new HostCPU(this->m_connection, ref));
    if (type == XenObjectType::HostMetrics)
        return QSharedPointer<XenObject>(new HostMetrics(this->m_connection, ref));
    if (type == XenObjectType::Message)
        return QSharedPointer<XenObject>(new Message(this->m_connection, ref));
    if (type == XenObjectType::Network)
        return QSharedPointer<XenObject>(new Network(this->m_connection, ref));
    if (type == XenObjectType::NetworkSriov)
        return QSharedPointer<XenObject>(new NetworkSriov(this->m_connection, ref));
    if (type == XenObjectType::PBD)
        return QSharedPointer<XenObject>(new PBD(this->m_connection, ref));
    if (type == XenObjectType::PCI)
        return QSharedPointer<XenObject>(new PCI(this->m_connection, ref));
    if (type == XenObjectType::PGPU)
        return QSharedPointer<XenObject>(new PGPU(this->m_connection, ref));
    if (type == XenObjectType::PIF)
        return QSharedPointer<XenObject>(new PIF(this->m_connection, ref));
    if (type == XenObjectType::PIFMetrics)
        return QSharedPointer<XenObject>(new PIFMetrics(this->m_connection, ref));
    if (type == XenObjectType::Pool)
        return QSharedPointer<XenObject>(new Pool(this->m_connection, ref));
    if (type == XenObjectType::Role)
        return QSharedPointer<XenObject>(new Role(this->m_connection, ref));
    if (type == XenObjectType::SR)
        return QSharedPointer<XenObject>(new SR(this->m_connection, ref));
    if (type == XenObjectType::Subject)
        return QSharedPointer<XenObject>(new Subject(this->m_connection, ref));
    if (type == XenObjectType::Task)
        return QSharedPointer<XenObject>(new Task(this->m_connection, ref));
    if (type == XenObjectType::Tunnel)
        return QSharedPointer<XenObject>(new Tunnel(this->m_connection, ref));
    if (type == XenObjectType::VBD)
        return QSharedPointer<XenObject>(new VBD(this->m_connection, ref));
    if (type == XenObjectType::VBDMetrics)
        return QSharedPointer<XenObject>(new VBDMetrics(this->m_connection, ref));
    if (type == XenObjectType::VDI)
        return QSharedPointer<XenObject>(new VDI(this->m_connection, ref));
    if (type == XenObjectType::VGPU)
        return QSharedPointer<XenObject>(new VGPU(this->m_connection, ref));
    if (type == XenObjectType::VGPUType)
        return QSharedPointer<XenObject>(new VGPUType(this->m_connection, ref));
    if (type == XenObjectType::VIF)
        return QSharedPointer<XenObject>(new VIF(this->m_connection, ref));
    if (type == XenObjectType::VLAN)
        return QSharedPointer<XenObject>(new VLAN(this->m_connection, ref));
    if (type == XenObjectType::VM)
        return QSharedPointer<XenObject>(new VM(this->m_connection, ref));
    if (type == XenObjectType::VMGuestMetrics)
        return QSharedPointer<XenObject>(new VMGuestMetrics(this->m_connection, ref));
    if (type == XenObjectType::VMMetrics)
        return QSharedPointer<XenObject>(new VMMetrics(this->m_connection, ref));
    if (type == XenObjectType::VTPM)
        return QSharedPointer<XenObject>(new VTPM(this->m_connection, ref));

    // Further server classes (C# Cache has a collection for each of them)
    if (type == XenObjectType::Blob)
        return QSharedPointer<XenObject>(new Blob(this->m_connection, ref));
    if (type == XenObjectType::Cluster)
        return QSharedPointer<XenObject>(new Cluster(this->m_connection, ref));
    if (type == XenObjectType::ClusterHost)
        return QSharedPointer<XenObject>(new ClusterHost(this->m_connection, ref));
    if (type == XenObjectType::Feature)
        return QSharedPointer<XenObject>(new Feature(this->m_connection, ref));
    if (type == XenObjectType::HostCrashdump)
        return QSharedPointer<XenObject>(new HostCrashdump(this->m_connection, ref));
    if (type == XenObjectType::HostPatch)
        return QSharedPointer<XenObject>(new HostPatch(this->m_connection, ref));
    if (type == XenObjectType::PoolPatch)
        return QSharedPointer<XenObject>(new PoolPatch(this->m_connection, ref));
    if (type == XenObjectType::PoolUpdate)
        return QSharedPointer<XenObject>(new PoolUpdate(this->m_connection, ref));
    if (type == XenObjectType::PUSB)
        return QSharedPointer<XenObject>(new PUSB(this->m_connection, ref));
    if (type == XenObjectType::SM)
        return QSharedPointer<XenObject>(new SM(this->m_connection, ref));
    if (type == XenObjectType::USBGroup)
        return QSharedPointer<XenObject>(new USBGroup(this->m_connection, ref));
    if (type == XenObjectType::User)
        return QSharedPointer<XenObject>(new User(this->m_connection, ref));
    if (type == XenObjectType::VMAppliance)
        return QSharedPointer<XenObject>(new VMAppliance(this->m_connection, ref));
    if (type == XenObjectType::VMPP)
        return QSharedPointer<XenObject>(new VMPP(this->m_connection, ref));
    if (type == XenObjectType::VMSS)
        return QSharedPointer<XenObject>(new VMSS(this->m_connection, ref));
    if (type == XenObjectType::VUSB)
        return QSharedPointer<XenObject>(new VUSB(this->m_connection, ref));

    return QSharedPointer<XenObject>();
}

void XenCache::refreshObject(XenObjectType type, const QString& ref)
{
    // TODO - consider migrating to QHash for better performance of lookups
    QSharedPointer<XenObject> obj;
    {
        QMutexLocker locker(&this->m_mutex);
        if (!this->m_objects.contains(type))
            return;
        auto it = this->m_objects[type].find(ref);
        if (it == this->m_objects[type].end())
            return;
        obj = it.value();
        if (obj)
            obj->SetEvicted(false);
    }

    if (obj)
        obj->Refresh();
}

void XenCache::evictObject(XenObjectType type, const QString& ref)
{
    QSharedPointer<XenObject> obj;
    {
        QMutexLocker locker(&this->m_mutex);
        if (!this->m_objects.contains(type))
            return;
        auto it = this->m_objects[type].find(ref);
        if (it == this->m_objects[type].end())
            return;
        obj = it.value();
        this->m_objects[type].remove(ref);
    }

    if (obj)
        obj->SetEvicted(true);
}

// NOTE: if you ever get the idea to cache this, keep in mind that pool ref changes when host leaves / joins a pool
// so we might need to hook to such events and invalidate any cached reference.
// Easy, but stupid solution is what we do now (and what C# version does) - always look it up from all cached data
QString XenCache::GetPoolRef() const
{
    QMutexLocker locker(&this->m_mutex);

    // Get all pool refs (there should be exactly one)
    if (this->m_cache.contains(XenObjectType::Pool) && !this->m_cache[XenObjectType::Pool].isEmpty())
        return this->m_cache[XenObjectType::Pool].firstKey();
    
    return QString();
}

QSharedPointer<Pool> XenCache::GetPool()
{
    QString pool_ref = this->GetPoolRef();
    if (pool_ref.isEmpty())
        return QSharedPointer<Pool>();

    QSharedPointer<Pool> pool = this->ResolveObject<Pool>(pool_ref);
    if (pool && pool->IsVisible())
        return pool;

    return QSharedPointer<Pool>();
}

QSharedPointer<Pool> XenCache::GetPoolOfOne()
{
    QString pool_ref = this->GetPoolRef();
    if (pool_ref.isEmpty())
        return QSharedPointer<Pool>();

    return this->ResolveObject<Pool>(pool_ref);
}
