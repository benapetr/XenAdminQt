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

#ifndef GLOBALTAGACTION_H
#define GLOBALTAGACTION_H

#include "../../asyncoperation.h"
#include <QList>
#include <QPair>

/**
 * @brief Renames or deletes a tag on all objects of one server or pool that have it
 *
 * Qt equivalent of C# Tags.RenameTagGlobally() and Tags.RemoveTagGlobally(), with an action for
 * each server, because each may need another login.
 */
class XENLIB_EXPORT GlobalTagAction : public AsyncOperation
{
    Q_OBJECT

    public:
        //! An empty newTag deletes the tag. To be created on the main thread
        GlobalTagAction(XenConnection* connection, const QString& tag, const QString& newTag, QObject* parent = nullptr);

        //! An action for each connected server that has objects with the tag
        static QList<AsyncOperation*> RenameEverywhere(const QString& tag, const QString& newTag);
        static QList<AsyncOperation*> DeleteEverywhere(const QString& tag);

        //! The connected servers that have objects with the tag
        static QList<XenConnection*> ConnectionsWithTag(const QString& tag);

    protected:
        void run() override;

    private:
        struct TaggedObject
        {
            QString typeName;
            QString ref;
            bool hasNewTag;
        };

        static QList<TaggedObject> taggedObjects(XenConnection* connection, const QString& tag, const QString& newTag);

        QString m_tag;
        QString m_newTag;
        QList<TaggedObject> m_objects;
};

#endif // GLOBALTAGACTION_H
