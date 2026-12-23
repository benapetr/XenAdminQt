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

#ifndef FOLDERACTION_H
#define FOLDERACTION_H

#include "../../asyncoperation.h"
#include "../../xenobjecttype.h"
#include <QList>
#include <QMap>
#include <QStringList>

/**
 * @brief Creates, moves (renames) or deletes folders on one server or pool
 *
 * Qt equivalent of the C# FolderAction family. A folder exists because objects are in it (their
 * other_config has its path) or because the pool lists it as empty. Folders with the same path
 * on several servers are shown as one, so moving or deleting one takes an action for each server:
 * use MoveEverywhere() and DeleteEverywhere(). Each asks for another login where the role on its
 * own server doesn't allow it, which the single action that C# uses for all servers can't.
 *
 * To be created on the main thread.
 */
class XENLIB_EXPORT FolderAction : public AsyncOperation
{
    Q_OBJECT

    public:
        static FolderAction* Create(XenConnection* connection, const QStringList& paths);
        //! Moves folders with everything in them, from the keys to the values. A new path with the same parent renames.
        //! Folders that are moved together take one action, because all of them can change the pool's list
        static FolderAction* Move(XenConnection* connection, const QMap<QString, QString>& paths);
        //! Deletes the folders and those in them; the objects are only taken out of them
        static FolderAction* Delete(XenConnection* connection, const QStringList& paths);

        //! An action for each connected server that has one of the folders
        static QList<AsyncOperation*> MoveEverywhere(const QMap<QString, QString>& paths);
        //! An action for each connected server that has one of the folders
        static QList<AsyncOperation*> DeleteEverywhere(const QStringList& paths);

        //! The connected servers that have one of the folders
        static QList<XenConnection*> ConnectionsWithFolder(const QStringList& paths);

    protected:
        void run() override;

    private:
        FolderAction(XenConnection* connection, const QString& title, const QString& description, const QString& doneDescription);

        struct ObjectMove
        {
            XenObjectType type;
            QString typeName;
            QString ref;
            QString newPath; // empty: not in a folder any more
        };

        //! Moves what is in the folder; with an empty newPath, takes it out of all folders
        void addMoves(const QString& oldPath, const QString& newPath);
        //! Emptied folders stay, unless they were moved or deleted
        void keepParent(const QString& path);
        void setEmptyFolders(const QStringList& emptyFolders);

        QList<ObjectMove> m_moves;
        QStringList m_emptyFolders;
        bool m_emptyFoldersChanged = false;
        bool m_nothingToCreate = false;
        QString m_doneDescription;
};

#endif // FOLDERACTION_H
