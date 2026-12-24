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

#ifndef HOSTBACKUPRESTOREACTION_H
#define HOSTBACKUPRESTOREACTION_H

#include "../../asyncoperation.h"

class Host;
class HttpClient;

/**
 * @brief Saves the control domain of a server to a file, or loads such a file to a server
 *
 * C# Equivalent: XenAdmin.Actions.HostBackupRestoreAction
 */
class XENLIB_EXPORT HostBackupRestoreAction : public AsyncOperation
{
    Q_OBJECT

    public:
        enum class Type
        {
            Backup,
            Restore
        };

        HostBackupRestoreAction(const QSharedPointer<Host>& host, Type type, const QString& fileName, QObject* parent = nullptr);

    protected:
        void run() override;

    private:
        void backup();
        void restore();
        //! Ends the operation because the file could not be transferred. The server's task knows the reason best.
        [[noreturn]] void transferFailed(const HttpClient& client, const QString& taskRef);

        QSharedPointer<Host> m_host;
        Type m_type;
        QString m_fileName;
};

#endif // HOSTBACKUPRESTOREACTION_H
