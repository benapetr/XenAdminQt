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

#ifndef XENOBJECT_H
#define XENOBJECT_H

#include <QObject>
#include <QString>
#include <QSharedPointer>
#include <QVariantMap>
#include <QPointer>
#include <QAtomicInt>
#include <QList>
#include <QMetaType>
#include "../xenlib_global.h"
#include "network/connection.h"
#include "xenobjecttype.h"

#define XENOBJECT_NULL "OpaqueRef:NULL"

class XenCache;
class XenConnection;

/**
 * @brief Base class for all XenAPI objects (Pool, Host, VM, SR, etc.)
 *
 * Qt equivalent of C# XenObject<T> base class. Provides common properties
 * and methods for all XenServer objects. Unlike the C# version which has
 * thousands of auto-generated properties, this is a lightweight wrapper
 * around cached QVariantMap data.
 *
 * Design philosophy:
 * - Minimal memory overhead (stores ref + connection only)
 * - Lazy property access (reads from cache on demand)
 * - Derived classes add typed accessors for common properties
 * - Full data available via data() for uncommon properties
 */
class XENLIB_EXPORT XenObject : public QObject
{
    Q_OBJECT

    public:
        static bool ValueIsNULL(const QString &value);
        static XenObjectType TypeFromString(const QString &name);
        //! @brief Convert object type to canonical type string for cache lookups
        static QString TypeToString(XenObjectType type);
        static int GetTotalObjectsCount() { return XenObject::totalObjects; }

        explicit XenObject(XenConnection* connection, const QString& opaqueRef, QObject* parent = nullptr);
        virtual ~XenObject();

        /**
         * @brief Get the XenAPI opaque reference for this object
         * @return Opaque reference (e.g., "OpaqueRef:12345678-...")
         */
        QString OpaqueRef() const
        {
            return this->m_opaqueRef;
        }

        /**
         * @brief Get the object's UUID
         * @return UUID string
         */
        virtual QString GetUUID() const;

        /**
         * @brief Get GetConnection this object belongs to
         * @return XenConnection pointer (may be null if disconnected)
         */
        XenConnection* GetConnection() const;

        //! Checks if underlying connection is existing and connected
        bool IsConnected() const;

        /**
         * @brief Get the object type string for cache lookups
         */
        QString GetObjectTypeName() const;

               //! @brief Get the object type
        virtual XenObjectType GetObjectType() const;

        /**
         * @brief Get the object's human-readable name
         * @return Name label
         */
        virtual QString GetName() const;

        /**
         * @brief Get the object's name with location suffix (e.g. "VM on 'host'")
         */
        virtual QString GetNameWithLocation() const;

        /**
         * @brief Get the location suffix for this object (e.g. "on 'host'", "in 'pool'")
         */
        virtual QString GetLocationString() const;

        /**
         * @brief Get the object's description
         * @return Name description
         */
        virtual QString GetDescription() const;

        /**
         * @brief Get the object's tags
         * @return QStringList of tags
         */
        QStringList GetTags() const;

        /**
         * @brief Get folder path (other_config["folder"])
         * @return Folder path or empty string if not set
         */
        QString GetFolderPath() const;

        /**
         * @brief Check if object is locked (operation in progress)
         * @return true if an action of ours has locked it
         */
        bool IsLocked() const;
        //! Counted, because several actions can work with the same storage. Prefer XenObjectLock.
        void Lock();
        void Unlock();

        /**
         * @brief Get all cached GetData for this object
         * @return QVariantMap with all XenAPI properties
         */
        QVariantMap GetData() const;
        void SetLocalData(const QVariantMap& data);

        /**
         * @brief Get other_config dictionary
         * @return Additional configuration key-value pairs
         */
        QVariantMap GetOtherConfig() const;
        virtual bool IsHidden() const;

        /**
         * @brief Whether this object should be shown in trees, searches and lists
         * @param showHiddenObjects The "Show hidden objects" view setting
         *
         * C# equivalent: IXenObject.Show(bool showHiddenVMs). The base implementation
         * shows everything; VM, SR, VDI, Network and PIF override it.
         */
        virtual bool Show(bool showHiddenObjects) const;

        /**
         * @brief Refresh object data from cache
         *
         * Call this after cache updates to emit dataChanged signal.
         * Derived classes should override to update specific properties.
         */
        virtual void Refresh();

        /**
         * @brief Check if object exists in cache
         * @return true if object data is available
         */
        bool IsValid() const;

        /**
         * @brief Mark object as evicted from cache
         *
         * Cache eviction should set this to true so consumers know the object is stale.
         */
        void SetEvicted(bool evicted)
        {
            this->m_evicted = evicted;
            if (evicted)
                emit this->Evicted();
        }

        /**
         * @brief Check if object was evicted from cache
         */
        bool IsEvicted() const
        {
            return this->m_evicted;
        }

        //! Returns a pointer to cache of related connection, in case there is no connection associated with this XenObject,
        //! or the connection was deleted meanwhile (somebody may keep an object of a removed server),
        //! dummy cache pointer is returned instead
        //! That means this is guaranteed to never return nullptr
        XenCache *GetCache() const;

    signals:
        /**
         * @brief Emitted when object data changes
         */
        void DataChanged();
        void Evicted();

    protected:
        /**
         * @brief Get property value from cache
         * @param key Property key
         * @param defaultValue Default if property doesn't exist
         * @return Property value
         */
        QVariant property(const QString& key, const QVariant& defaultValue = QVariant()) const;

        /**
         * @brief Get typed property value
         */
        QString stringProperty(const QString& key, const QString& defaultValue = QString()) const;
        bool boolProperty(const QString& key, bool defaultValue = false) const;
        int intProperty(const QString& key, int defaultValue = 0) const;
        qint64 longProperty(const QString& key, qint64 defaultValue = 0) const;
        QStringList stringListProperty(const QString& key) const;

    private:
        QPointer<XenConnection> m_connection;
        QString m_opaqueRef;
        bool m_evicted = false;
        // So that we don't need to call GetConnection() so much. Belongs to the connection: use GetCache().
        XenCache *m_cache;
        void notifyLockChanged();
        QAtomicInt m_locks;
        QVariantMap m_localData;

        static int totalObjects;
};

Q_DECLARE_METATYPE(QSharedPointer<XenObject>)

//! Locks objects while an action works with them, so that commands don't offer anything else for them
class XENLIB_EXPORT XenObjectLock
{
    public:
        explicit XenObjectLock(const QList<QSharedPointer<XenObject>>& objects);
        ~XenObjectLock();
        Q_DISABLE_COPY(XenObjectLock)

    private:
        QList<QSharedPointer<XenObject>> m_objects;
};

#endif // XENOBJECT_H
