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

// C# equivalents: PoolMetadata in VdiLoadMetadataAction.cs, VdiOpenDatabaseAction.cs

#ifndef DRDATABASE_H
#define DRDATABASE_H

#include "xenlib_global.h"
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantList>

namespace XenAPI
{
    class Session;
}

//! A VM or a vApp in the configuration that a pool keeps on its storage. It isn't in any cache.
struct XENLIB_EXPORT DrObject
{
    bool isAppliance = false;
    QString ref; //!< Only valid in the database that it was read from, see DrDatabase
    QString uuid;
    QString name;
    qint64 version = 0; //!< Of a VM: grows with each recovery
    QStringList vmRefs; //!< Of a vApp

    //! "VM 'name'" or "vApp 'name'"
    QString GetTitle() const;
};

//! What can be recovered of a pool, or what the user selected of that
struct XENLIB_EXPORT DrPoolMetadata
{
    QString vdiRef; //!< The disk that has the configuration
    QString srName;
    QString poolUuid;
    QString poolName;
    QList<DrObject> appliances;
    QList<DrObject> vms; //!< Including those in the vApps

    QList<DrObject> GetApplianceVMs(const DrObject& appliance) const;
    //! The VMs that are not in a vApp
    QList<DrObject> GetSingleVMs() const;
    //! What is recovered in one step each: the vApps and the single VMs
    QList<DrObject> GetRecoverables() const;
};

//! A pool configuration on a disk, opened for reading. All of it can throw what the server answers.
class XENLIB_EXPORT DrDatabase
{
    public:
        //! The database can only be used as long as the session and on the thread that made it
        DrDatabase(XenAPI::Session* session, const QString& vdiRef);
        ~DrDatabase();
        DrDatabase(const DrDatabase&) = delete;
        DrDatabase& operator=(const DrDatabase&) = delete;

        //! Fills in the pool, its vApps and its VMs
        void Read(DrPoolMetadata& metadata) const;

        //! The records of the SRs that the pool needs for recovering the object and that it hasn't attached
        QList<QVariantMap> GetMissingSRs(const DrObject& object) const;
        //! How the pool that owned the SR was connected to it. Empty if unknown
        QVariantMap GetDeviceConfig(const QVariantMap& srRecord) const;
        //! Throws if the pool can't recover the object
        void AssertCanBeRecovered(const DrObject& object) const;
        //! Starts to recover the object, replacing what the pool has of it. Returns the task
        QString Recover(const DrObject& object) const;

    private:
        //! Calls a method on the opened database instead of the one of the pool
        QVariant call(const QString& method, const QVariantList& params = QVariantList()) const;
        QVariant callFor(const DrObject& object, const QString& method, const QString& prefix = QString(), const QVariantList& more = QVariantList()) const;

        XenAPI::Session* m_session;
        QString m_databaseSession; //!< What the server gave us for reading. Not to be logged
};

#endif // DRDATABASE_H
