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

#include "role.h"
#include "network/connection.h"
#include "session.h"
#include "friendlynames.h"
#include "../xencache.h"
#include <QDebug>
#include <QSet>
#include <algorithm>

Role::Role(XenConnection* connection, const QString& opaqueRef, QObject* parent)  : XenObject(connection, opaqueRef, parent)
{
}

Role::~Role()
{
}

QStringList Role::SubroleRefs() const
{
    return this->property("subroles").toStringList();
}

bool Role::IsInternal() const
{
    return this->boolProperty("is_internal", false);
}

QString Role::FriendlyName() const
{
    const QString friendly = FriendlyNames::getString(QStringLiteral("Role.%1.NameLabel").arg(this->GetName()));
    return friendly.isEmpty() ? this->GetName() : friendly;
}

QString Role::FriendlyDescription() const
{
    return FriendlyNames::getString(QStringLiteral("Role.%1.Description").arg(this->GetName().toLower()));
}

int Role::Rank() const
{
    static const QStringList ranks = {"read-only", "vm-operator", "vm-admin", "vm-power-admin", "pool-operator", "pool-admin"};
    return ranks.indexOf(this->GetName().toLower());
}

bool Role::IsAssignable() const
{
    return !this->IsInternal() && !this->SubroleRefs().isEmpty();
}

namespace
{
    const QString KeySplitter = QStringLiteral("/key:");

    //! C# RbacMethod: the server's names are in lower case and have no asynchronous variants
    QString normalizedMethod(const QString& method)
    {
        QString name = method.toLower();
        if (name.startsWith(QLatin1String("async.")))
            name.remove(0, 6);
        const int key = name.indexOf(KeySplitter);
        return name.left(key).remove(QStringLiteral("async_")) + (key < 0 ? QString() : name.mid(key));
    }

    bool matchesKey(const QString& permission, const QString& methodWithKey)
    {
        if (permission.endsWith('*')) // e.g. vm.add_to_other_config/key:xencenter.customfields.*
            return methodWithKey.startsWith(permission.left(permission.size() - 1));
        return permission == methodWithKey;
    }
}

QString Role::MethodWithKey(const QString& method, const QString& key)
{
    return method + KeySplitter + key;
}

QString Role::FriendlyList(const QList<QSharedPointer<Role>>& roles)
{
    QStringList names;
    for (const QSharedPointer<Role>& role : roles)
    {
        if (!role->IsInternal())
            names.append(role->FriendlyName());
    }
    return names.join(QStringLiteral(", "));
}

QList<QSharedPointer<Role>> Role::ValidRoles(XenConnection* connection, const QString& method)
{
    return ValidRoles(connection, QStringList(method));
}

QList<QSharedPointer<Role>> Role::ValidRoles(XenConnection* connection, const QStringList& methods)
{
    QList<QSharedPointer<Role>> validRoles;
    XenCache* cache = connection ? connection->GetCache() : nullptr;
    if (!cache || methods.isEmpty())
        return validRoles;

    QStringList normalized;
    QSet<QString> wanted;
    for (const QString& method : methods)
    {
        const QString name = normalizedMethod(method);
        normalized.append(name);
        wanted.insert(name.section(KeySplitter, 0, 0));
    }

    // The permissions of each parent role, only those about the wanted calls
    QList<QSharedPointer<Role>> roles;
    QList<QSet<QString>> granted;
    QSet<QString> known;
    for (const QSharedPointer<XenObject>& object : cache->GetAll(XenObjectType::Role))
    {
        QSharedPointer<Role> role = qSharedPointerDynamicCast<Role>(object);
        const QStringList subroles = role ? role->SubroleRefs() : QStringList();
        if (subroles.isEmpty())
            continue;
        QSet<QString> permissions;
        for (const QString& subroleRef : subroles)
        {
            // C# Role.CanPerform: the subrole's name is the call
            const QString name = cache->ResolveObjectData(XenObjectType::Role, subroleRef).value("name_label").toString().toLower();
            if (wanted.contains(name.section(KeySplitter, 0, 0)))
                permissions.insert(name);
        }
        roles.append(role);
        granted.append(permissions);
        known.unite(permissions);
    }

    bool first = true;
    for (const QString& method : normalized)
    {
        // As the server does (rbac.ml): a key that has a permission of its own needs that one, other keys the call's
        QString permission = method.section(KeySplitter, 0, 0);
        if (method.contains(KeySplitter))
        {
            for (const QString& name : known)
            {
                if (name.contains(KeySplitter) && matchesKey(name, method))
                {
                    permission = name;
                    break;
                }
            }
        }
        if (!known.contains(permission))
        {
            qDebug() << "Role: no role is known to allow" << method;
            continue;
        }

        QList<QSharedPointer<Role>> able;
        for (int i = 0; i < roles.size(); ++i)
        {
            if (granted.at(i).contains(permission) && (first || validRoles.contains(roles.at(i))))
                able.append(roles.at(i));
        }
        validRoles = able;
        first = false;
    }
    return validRoles;
}

QList<QSharedPointer<Role>> Role::SessionRoles(XenConnection* connection, const XenAPI::Session* session)
{
    QList<QSharedPointer<Role>> roles;
    XenCache* cache = connection ? connection->GetCache() : nullptr;
    if (!session && connection)
        session = connection->GetSession();
    if (!cache || !session)
        return roles;

    const QStringList permissions = session->GetPermissions();
    for (const QSharedPointer<XenObject>& object : cache->GetAll(XenObjectType::Role))
    {
        QSharedPointer<Role> role = qSharedPointerDynamicCast<Role>(object);
        if (role && !role->SubroleRefs().isEmpty() && permissions.contains(role->GetName(), Qt::CaseInsensitive))
            roles.append(role);
    }
    return roles;
}

bool Role::ConnectionRequiresRbac(XenConnection* connection)
{
    const XenAPI::Session* session = connection ? connection->GetSession() : nullptr;
    return session && session->IsLoggedIn() && !session->IsLocalSuperuser();
}

QString Role::SessionRoleDescription(XenConnection* connection, const XenAPI::Session* session)
{
    if (!session && connection)
        session = connection->GetSession();
    if (session && session->IsLocalSuperuser())
        return session->UserFriendlyName();

    QList<QSharedPointer<Role>> roles = SessionRoles(connection, session);
    std::sort(roles.begin(), roles.end(), [](const QSharedPointer<Role>& a, const QSharedPointer<Role>& b) { return a->Rank() > b->Rank(); });
    return FriendlyList(roles);
}

QString Role::SessionHighestRole(XenConnection* connection)
{
    const XenAPI::Session* session = connection ? connection->GetSession() : nullptr;
    if (session && session->IsLocalSuperuser())
        return session->UserFriendlyName();

    QSharedPointer<Role> highest;
    for (const QSharedPointer<Role>& role : SessionRoles(connection))
    {
        if (!highest || role->Rank() > highest->Rank())
            highest = role;
    }
    return highest ? highest->FriendlyName() : tr("<unknown role>");
}

bool Role::SessionIsReadOnly(XenConnection* connection)
{
    if (!ConnectionRequiresRbac(connection))
        return false;
    const QList<QSharedPointer<Role>> roles = SessionRoles(connection);
    return !roles.isEmpty() && std::all_of(roles.begin(), roles.end(), [](const QSharedPointer<Role>& role) { return role->Rank() == 0; });
}

bool Role::SessionCanPerform(XenConnection* connection, const QString& method)
{
    return SessionCanPerform(connection, QStringList(method));
}

bool Role::SessionCanPerform(XenConnection* connection, const QStringList& methods, QList<QSharedPointer<Role>>* allowedRoles)
{
    XenAPI::Session* session = connection ? connection->GetSession() : nullptr;
    if (!session || session->IsLocalSuperuser() || methods.isEmpty())
        return true;

    const QList<QSharedPointer<Role>> valid = ValidRoles(connection, methods);
    if (allowedRoles)
        *allowedRoles = valid;
    if (valid.isEmpty())
        return true;

    const QStringList permissions = session->GetPermissions();
    for (const QSharedPointer<Role>& role : valid)
    {
        if (permissions.contains(role->GetName(), Qt::CaseInsensitive))
            return true;
    }
    return false;
}
