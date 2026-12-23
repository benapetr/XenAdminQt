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

#include "globaltagaction.h"
#include "../../network/connection.h"
#include "../../network/connectionsmanager.h"
#include "../../xenapi/xenapi_Object.h"
#include "../../xenobject.h"
#include "../../../xencache.h"

GlobalTagAction::GlobalTagAction(XenConnection* connection, const QString& tag, const QString& newTag, QObject* parent)
    : AsyncOperation(connection, newTag.isEmpty() ? tr("Delete Tag '%1'").arg(tag) : tr("Rename Tag '%1'").arg(tag),
                     newTag.isEmpty() ? tr("Deleting tag '%1'...").arg(tag) : tr("Renaming tag '%1'...").arg(tag), parent),
      m_tag(tag), m_newTag(newTag), m_objects(taggedObjects(connection, tag, newTag))
{
    for (const TaggedObject& object : std::as_const(this->m_objects))
    {
        this->AddApiMethodToRoleCheck(object.typeName + ".remove_tags");
        if (!newTag.isEmpty() && !object.hasNewTag)
            this->AddApiMethodToRoleCheck(object.typeName + ".add_tags");
    }
}

QList<GlobalTagAction::TaggedObject> GlobalTagAction::taggedObjects(XenConnection* connection, const QString& tag, const QString& newTag)
{
    QList<TaggedObject> objects;
    XenCache* cache = connection && connection->IsConnected() ? connection->GetCache() : nullptr;
    if (!cache)
        return objects;

    for (const auto& item : cache->GetXenSearchableObjects())
    {
        if (item.first == XenObjectType::Folder)
            continue;
        const QStringList tags = cache->ResolveObjectData(item.first, item.second).value("tags").toStringList();
        if (tags.contains(tag))
            objects.append({XenObject::TypeToString(item.first), item.second, tags.contains(newTag)});
    }
    return objects;
}

QList<XenConnection*> GlobalTagAction::ConnectionsWithTag(const QString& tag)
{
    QList<XenConnection*> connections;
    for (XenConnection* connection : Xen::ConnectionsManager::instance()->GetAllConnections())
    {
        if (!taggedObjects(connection, tag, QString()).isEmpty())
            connections.append(connection);
    }
    return connections;
}

QList<AsyncOperation*> GlobalTagAction::RenameEverywhere(const QString& tag, const QString& newTag)
{
    QList<AsyncOperation*> actions;
    for (XenConnection* connection : ConnectionsWithTag(tag))
        actions.append(new GlobalTagAction(connection, tag, newTag));
    return actions;
}

QList<AsyncOperation*> GlobalTagAction::DeleteEverywhere(const QString& tag)
{
    return RenameEverywhere(tag, QString());
}

void GlobalTagAction::run()
{
    int done = 0;
    for (const TaggedObject& object : std::as_const(this->m_objects))
    {
        if (this->IsCancelled())
            return;
        // The new one first, so that a failure doesn't leave the object without either
        if (!this->m_newTag.isEmpty() && !object.hasNewTag)
            XenAPI::Object::add_tags(this->GetSession(), object.typeName, object.ref, this->m_newTag);
        XenAPI::Object::remove_tags(this->GetSession(), object.typeName, object.ref, this->m_tag);
        this->SetPercentComplete(100 * ++done / this->m_objects.size());
    }
    this->SetDescription(this->m_newTag.isEmpty() ? tr("Deleted tag '%1'").arg(this->m_tag) : tr("Renamed tag '%1'").arg(this->m_tag));
}
