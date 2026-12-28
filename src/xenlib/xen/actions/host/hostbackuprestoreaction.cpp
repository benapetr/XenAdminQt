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

#include "hostbackuprestoreaction.h"
#include "../../host.h"
#include "../../network/connection.h"
#include "../../network/httpclient.h"
#include "../../role.h"
#include "../../session.h"
#include "../../xenapi/xenapi_Task.h"
#include "../../../utils/misc.h"
#include <QFile>
#include <QFileInfo>
#include <QThread>
#include <stdexcept>

namespace
{
    // After a failed transfer the server ends the task at once, if it knows about the transfer at all
    const int kFailedTaskChecks = 6;
    const int kFailedTaskIntervalMs = 500;
    const int kUploadShare = 95;

    //! Before the server is asked, because its task would fail too then and hide the reason
    void checkFile(const QString& fileName, QIODevice::OpenMode mode)
    {
        QFile file(fileName);
        if (!file.open(mode))
            throw std::runtime_error(HostBackupRestoreAction::tr("The file '%1' could not be opened: %2").arg(fileName, file.errorString()).toStdString());
    }
}

HostBackupRestoreAction::HostBackupRestoreAction(const QSharedPointer<Host>& host, Type type, const QString& fileName, QObject* parent)
    : AsyncOperation(host ? host->GetConnection() : nullptr,
                     (type == Type::Backup ? tr("Backing up server '%1'") : tr("Restoring server '%1'")).arg(host ? host->GetName() : QString()),
                     QString(), parent),
      m_host(host), m_type(type), m_fileName(fileName)
{
    if (!host)
        throw std::invalid_argument("Host cannot be null");

    this->setAppliesToFromObject(host);
    this->SetSafeToExit(false);
    this->AddApiMethodToRoleCheck(type == Type::Backup ? "http/get_host_backup" : "http/put_host_restore");
    this->AddApiMethodToRoleCheck("task.create");
}

void HostBackupRestoreAction::run()
{
    this->SetDescription(this->GetTitle());
    if (this->m_type == Type::Backup)
        this->backup();
    else
        this->restore();
}

void HostBackupRestoreAction::backup()
{
    const QString name = this->m_host->GetName();
    const QString address = this->m_host->GetAddress();

    // Only gets its name once the server says that it is complete, so that nobody relies on half a backup and an
    // older one isn't lost
    const QString partial = this->m_fileName + ".part";
    checkFile(partial, QIODevice::WriteOnly);

    const QString task = XenAPI::Task::Create(this->GetSession(), "get_host_backup_task", address);
    this->SetRelatedTaskRef(task);
    try
    {
        HttpClient client;
        const bool received = client.getFile(address, "/host_backup", {{"task_id", task}, {"session_id", this->GetSession()->GetSessionID()}}, partial,
            [this, name](qint64 bytes) { this->SetDescription(tr("Backing up server '%1' (%2 received)...").arg(name, Misc::FormatSize(bytes))); },
            [this]() { return this->IsCancelRequested(); });
        if (!received)
            this->transferFailed(client, task);

        this->pollToCompletion(task);
        if (QFileInfo(partial).size() == 0)
            throw std::runtime_error(tr("The server sent an empty backup.").toStdString());
        if ((QFile::exists(this->m_fileName) && !QFile::remove(this->m_fileName)) || !QFile::rename(partial, this->m_fileName))
            throw std::runtime_error(tr("The file '%1' could not be written.").arg(this->m_fileName).toStdString());
    } catch (...)
    {
        QFile::remove(partial);
        throw;
    }
    this->SetDescription(tr("Server '%1' backed up.").arg(name));
}

void HostBackupRestoreAction::restore()
{
    const QString address = this->m_host->GetAddress();
    checkFile(this->m_fileName, QIODevice::ReadOnly);
    const QString task = XenAPI::Task::Create(this->GetSession(), "put_host_restore_task", address);
    this->SetRelatedTaskRef(task);

    HttpClient client;
    const bool sent = client.putFile(this->m_fileName, address, "/host_restore", {{"task_id", task}, {"session_id", this->GetSession()->GetSessionID()}},
                                     [this](int percent) { this->SetPercentComplete(percent * kUploadShare / 100); },
                                     [this]() { return this->IsCancelRequested(); });
    if (!sent)
        this->transferFailed(client, task);

    this->pollToCompletion(task, kUploadShare, 100);
    this->SetDescription(tr("Server '%1' restored.").arg(this->m_host->GetName()));
}

void HostBackupRestoreAction::transferFailed(const HttpClient& client, const QString& taskRef)
{
    // C# waits until the task ends, but it never does if the server didn't get the request
    try
    {
        bool ended = this->IsCancelRequested();
        for (int i = 0; i < kFailedTaskChecks && !ended; ++i)
        {
            if (i > 0)
                QThread::msleep(kFailedTaskIntervalMs);
            ended = this->pollTask(taskRef, 0, 100) || this->IsCancelRequested();
        }
        if (!ended)
            this->cancelRelatedTask();
    } catch (const std::exception&)
    {
        this->destroyTask();
        this->checkCancelled();
        if (!client.IsDiskFull() && !client.lastError().startsWith("HTTP error 403"))
            throw;
    }
    this->destroyTask();

    this->checkCancelled();
    if (client.lastError().startsWith("HTTP error 403"))
        throw std::runtime_error(tr("A %1 user cannot perform this action.").arg(Role::SessionHighestRole(this->GetConnection())).toStdString());
    throw std::runtime_error(client.lastError().toStdString());
}
