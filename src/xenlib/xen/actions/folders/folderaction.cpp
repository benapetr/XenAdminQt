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

#include "folderaction.h"
#include "../../network/connection.h"
#include "../../network/connectionsmanager.h"
#include "../../pool.h"
#include "../../xenapi/xenapi_Object.h"
#include "../../../folders/foldersmanager.h"
#include "../../../xencache.h"
#include <algorithm>
#include <stdexcept>

namespace
{
    bool isInFolder(const QString& path, const QString& folder)
    {
        return path == folder || path.startsWith(folder + FoldersManager::PATH_SEPARATOR);
    }

    bool hasFolder(XenConnection* connection, const QString& path)
    {
        return connection && connection->IsConnected() && connection->GetCache()
            && connection->GetCache()->Contains(XenObjectType::Folder, path);
    }
}

FolderAction::FolderAction(XenConnection* connection, const QString& title, const QString& description, const QString& doneDescription)
    : AsyncOperation(connection, title, description, nullptr), m_doneDescription(doneDescription)
{
    this->m_emptyFolders = FoldersManager::instance()->EmptyFolders(connection);
}

FolderAction* FolderAction::Create(XenConnection* connection, const QStringList& paths)
{
    FolderAction* action = new FolderAction(connection,
                                            paths.size() == 1 ? tr("Create new folder '%1'").arg(paths.first())
                                                              : tr("Create new folders '%1'").arg(paths.join("; ")),
                                            paths.size() == 1 ? tr("Creating new folder...") : tr("Creating new folders..."),
                                            paths.size() == 1 ? tr("Created new folder") : tr("Created new folders"));
    QStringList emptyFolders = action->m_emptyFolders;
    for (const QString& path : paths)
    {
        if (!emptyFolders.contains(path))
            emptyFolders.append(path);
        action->AddAppliesTo(path);
    }
    action->m_nothingToCreate = emptyFolders == action->m_emptyFolders;
    action->setEmptyFolders(emptyFolders);
    return action;
}

FolderAction* FolderAction::Move(XenConnection* connection, const QMap<QString, QString>& paths)
{
    const QString oldPath = paths.firstKey();
    const QString newPath = paths.first();
    const bool rename = FoldersManager::GetParent(oldPath) == FoldersManager::GetParent(newPath);
    const QString title = rename ? tr("Renaming folder '%1' to '%2'...").arg(FoldersManager::PointToPath(oldPath).last(), FoldersManager::PointToPath(newPath).last())
        : paths.size() == 1 ? tr("Moving folder '%1' to '%2'...").arg(oldPath, FoldersManager::GetParent(newPath))
                            : tr("Moving folders to '%1'...").arg(FoldersManager::GetParent(newPath));
    FolderAction* action = new FolderAction(connection, title, rename ? tr("Renaming...") : tr("Moving..."), rename ? tr("Renamed") : tr("Moved"));

    QStringList emptyFolders = action->m_emptyFolders;
    for (auto it = paths.constBegin(); it != paths.constEnd(); ++it)
    {
        if (!hasFolder(connection, it.key()))
            continue;
        action->AddAppliesTo(it.key());
        action->AddAppliesTo(it.value());
        const int movesBefore = action->m_moves.size();
        action->addMoves(it.key(), it.value());
        bool keepsFolder = action->m_moves.size() > movesBefore;
        for (QString& folder : emptyFolders)
        {
            if (isInFolder(folder, it.key()))
            {
                folder = it.value() + folder.mid(it.key().size());
                keepsFolder = true;
            }
        }
        if (!keepsFolder)
            emptyFolders.append(it.value());
    }
    emptyFolders.removeDuplicates();
    action->setEmptyFolders(emptyFolders);
    for (auto it = paths.constBegin(); it != paths.constEnd(); ++it)
        action->keepParent(it.key());
    return action;
}

FolderAction* FolderAction::Delete(XenConnection* connection, const QStringList& paths)
{
    FolderAction* action = new FolderAction(connection,
                                            paths.size() == 1 ? tr("Delete folder '%1'").arg(paths.first()) : tr("Delete folders"),
                                            paths.size() == 1 ? tr("Deleting folder...") : tr("Deleting folders..."),
                                            paths.size() == 1 ? tr("Deleted folder") : tr("Deleted folders"));
    QStringList emptyFolders = action->m_emptyFolders;
    for (const QString& path : paths)
    {
        action->AddAppliesTo(path);
        action->addMoves(path, QString());
        for (int i = emptyFolders.size() - 1; i >= 0; --i)
        {
            if (isInFolder(emptyFolders.at(i), path))
                emptyFolders.removeAt(i);
        }
    }
    action->setEmptyFolders(emptyFolders);
    for (const QString& path : paths)
        action->keepParent(path);
    return action;
}

QList<XenConnection*> FolderAction::ConnectionsWithFolder(const QStringList& paths)
{
    QList<XenConnection*> connections;
    for (XenConnection* connection : Xen::ConnectionsManager::instance()->GetAllConnections())
    {
        if (std::any_of(paths.cbegin(), paths.cend(), [connection](const QString& path) { return hasFolder(connection, path); }))
            connections.append(connection);
    }
    return connections;
}

QList<AsyncOperation*> FolderAction::MoveEverywhere(const QMap<QString, QString>& paths)
{
    QList<AsyncOperation*> actions;
    for (XenConnection* connection : ConnectionsWithFolder(paths.keys()))
        actions.append(Move(connection, paths));
    return actions;
}

QList<AsyncOperation*> FolderAction::DeleteEverywhere(const QStringList& paths)
{
    QList<AsyncOperation*> actions;
    for (XenConnection* connection : ConnectionsWithFolder(paths))
    {
        QStringList here;
        for (const QString& path : paths)
        {
            if (hasFolder(connection, path))
                here.append(path);
        }
        actions.append(Delete(connection, here));
    }
    return actions;
}

void FolderAction::addMoves(const QString& oldPath, const QString& newPath)
{
    XenCache* cache = this->GetConnection()->GetCache();
    for (const auto& item : cache->GetXenSearchableObjects())
    {
        if (item.first == XenObjectType::Folder)
            continue;
        const QString path = FoldersManager::FolderPathFromRecord(cache->ResolveObjectData(item.first, item.second));
        if (!isInFolder(path, oldPath))
            continue;

        const bool known = std::any_of(this->m_moves.cbegin(), this->m_moves.cend(), [&item](const ObjectMove& move) { return move.ref == item.second; });
        if (known) // a folder and one in it are both selected
            continue;
        const QString typeName = XenObject::TypeToString(item.first);
        this->m_moves.append({item.first, typeName, item.second, newPath.isEmpty() ? QString() : newPath + path.mid(oldPath.size())});
        this->AddApiMethodToRoleCheck(typeName + ".remove_from_other_config", FoldersManager::FOLDER_KEY);
        if (!newPath.isEmpty())
            this->AddApiMethodToRoleCheck(typeName + ".add_to_other_config", FoldersManager::FOLDER_KEY);
    }
}

void FolderAction::keepParent(const QString& path)
{
    const QString parent = FoldersManager::GetParent(path);
    if (parent.isEmpty() || parent == FoldersManager::PATH_SEPARATOR || !hasFolder(this->GetConnection(), parent))
        return;

    // Not if it is being deleted too, or still has something in it
    for (const QString& deleted : this->GetAppliesToList())
    {
        if (deleted.startsWith(FoldersManager::PATH_SEPARATOR) && isInFolder(parent, deleted))
            return;
    }
    for (const QString& folder : std::as_const(this->m_emptyFolders))
    {
        if (isInFolder(folder, parent))
            return;
    }
    XenCache* cache = this->GetConnection()->GetCache();
    for (const auto& item : cache->GetXenSearchableObjects())
    {
        if (item.first == XenObjectType::Folder || !isInFolder(FoldersManager::FolderPathFromRecord(cache->ResolveObjectData(item.first, item.second)), parent))
            continue;
        const auto move = std::find_if(this->m_moves.cbegin(), this->m_moves.cend(), [&item](const ObjectMove& move) { return move.ref == item.second; });
        if (move == this->m_moves.cend() || isInFolder(move->newPath, parent))
            return;
    }
    this->setEmptyFolders(this->m_emptyFolders + QStringList(parent));
}

void FolderAction::setEmptyFolders(const QStringList& emptyFolders)
{
    QStringList sorted = emptyFolders;
    sorted.sort();
    if (sorted == this->m_emptyFolders)
        return;
    this->m_emptyFolders = sorted;
    this->m_emptyFoldersChanged = true;
    this->AddApiMethodToRoleCheck("pool.remove_from_other_config", FoldersManager::EMPTY_FOLDERS_KEY);
    if (!sorted.isEmpty())
        this->AddApiMethodToRoleCheck("pool.add_to_other_config", FoldersManager::EMPTY_FOLDERS_KEY);
}

void FolderAction::run()
{
    if (this->m_nothingToCreate)
        throw std::runtime_error(tr("Folder with this name already exists").toStdString());

    QPointer<XenConnection> connection = this->GetConnection();
    FoldersManager* manager = FoldersManager::instance();
    int done = 0;
    for (const ObjectMove& move : std::as_const(this->m_moves))
    {
        if (this->IsCancelled())
            return;
        if (move.newPath.isEmpty())
            XenAPI::Object::remove_from_other_config(this->GetSession(), move.typeName, move.ref, FoldersManager::FOLDER_KEY);
        else
            XenAPI::Object::set_in_other_config(this->GetSession(), move.typeName, move.ref, FoldersManager::FOLDER_KEY, move.newPath);
        // The cache is changed on the main thread only, where the server's events change it too
        QMetaObject::invokeMethod(manager, [manager, connection, move]() { manager->SetCachedFolder(connection, move.type, move.ref, move.newPath); }, Qt::QueuedConnection);
        this->SetPercentComplete(90 * ++done / this->m_moves.size());
    }

    // Last, so that a failure leaves too many folders rather than too few
    if (this->m_emptyFoldersChanged && !this->IsCancelled())
    {
        const QSharedPointer<Pool> pool = connection && connection->GetCache() ? connection->GetCache()->GetPoolOfOne() : QSharedPointer<Pool>();
        if (!pool)
            throw std::runtime_error(tr("The pool was not found").toStdString());
        const QStringList folders = this->m_emptyFolders;
        if (folders.isEmpty())
            XenAPI::Object::remove_from_other_config(this->GetSession(), "pool", pool->OpaqueRef(), FoldersManager::EMPTY_FOLDERS_KEY);
        else
            XenAPI::Object::set_in_other_config(this->GetSession(), "pool", pool->OpaqueRef(), FoldersManager::EMPTY_FOLDERS_KEY, folders.join(FoldersManager::EMPTY_FOLDERS_SEPARATOR));
        QMetaObject::invokeMethod(manager, [manager, connection, folders]() { manager->SetCachedEmptyFolders(connection, folders); }, Qt::QueuedConnection);
    }
    this->SetPercentComplete(100);
    this->SetDescription(this->m_doneDescription);
}
