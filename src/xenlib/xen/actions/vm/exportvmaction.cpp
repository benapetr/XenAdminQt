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

#include "exportvmaction.h"
#include "../../network/httpclient.h"
#include "../../network/connection.h"
#include "../../session.h"
#include "../../xenapi/xenapi_VM.h"
#include "../../xenapi/xenapi_Pool.h"
#include "../../xenapi/xenapi_Task.h"
#include "../../vm.h"
#include "../../pool.h"
#include "../../host.h"
#include "../../failure.h"
#include "../../../xencache.h"
#include "../../../xva/xvaverifier.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QDebug>

ExportVmAction::ExportVmAction(QSharedPointer<VM> vm,
                               QSharedPointer<Host> host,
                               const QString& filename,
                               bool verify,
                               QObject* parent)
    : AsyncOperation(tr("Exporting VM"), tr("Preparing export..."), parent)
    , m_vm(vm)
    , m_host(host)
    , filename_(filename)
    , verify_(verify)
    , progressThread_(nullptr)
{
    if (!vm)
        throw std::invalid_argument("VM cannot be null");
    this->m_connection = vm->GetConnection();
    this->SetSafeToExit(false);
    
    // Get VM name for title
    QString vmName = this->m_vm && this->m_vm->IsValid() ? this->m_vm->GetName() : "VM";
    this->SetTitle(tr("Export %1 to backup file").arg(vmName));

    // RBAC dependencies (matches C# ExportVmAction)
    this->AddApiMethodToRoleCheck("task.create");
    this->AddApiMethodToRoleCheck("http/get_export");
}

ExportVmAction::~ExportVmAction()
{
    if (this->progressThread_)
    {
        this->progressThread_->quit();
        this->progressThread_->wait();
        delete this->progressThread_;
    }
}

void ExportVmAction::progressPoll()
{
    try
    {
        // Poll task progress — mirrors C# ProgressPoll() which calls PollToCompletion()
        this->pollToCompletion(this->GetRelatedTaskRef(), 0, this->verify_ ? 50 : 95);
    }
    catch (const std::exception& e)
    {
        if (this->exception_.isEmpty())
            this->exception_ = e.what();
    }
}

void ExportVmAction::run()
{
    this->SetSafeToExit(false);
    this->SetDescription(tr("Export in progress..."));

    if (!this->GetConnection() || !this->GetSession())
    {
        this->setError("No connection or session available");
        this->setState(OperationState::Failed);
        return;
    }

    // Get VM name and UUID
    QString vmName = this->m_vm->GetName();
    QString vmUuid;
    
    try
    {
        QVariantMap vmRecord = XenAPI::VM::get_record(this->GetSession(), this->m_vm->OpaqueRef());
        vmUuid = vmRecord.value("uuid").toString();
    }
    catch (const std::exception& e)
    {
        this->setError(QString("Failed to get VM details: %1").arg(e.what()));
        this->setState(OperationState::Failed);
        return;
    }

    // Determine target host
    QString targetHost = this->GetConnection()->GetHostname();
    if (this->m_host && this->m_host->IsValid())
    {
        targetHost = this->m_host->GetAddress();
    }

    qDebug() << "ExportVmAction: Downloading from" << targetHost;

    // Create export task
    QString taskRef;
    try
    {
        taskRef = XenAPI::Task::Create(this->GetSession(),
                                       "export",
                                       QString("Exporting %1 to backup file").arg(vmName));
        this->SetRelatedTaskRef(taskRef);
        
        qDebug() << "ExportVmAction: Created task" << taskRef;
    }
    catch (const std::exception& e)
    {
        this->setError(QString("Failed to create export task: %1").arg(e.what()));
        this->setState(OperationState::Failed);
        return;
    }

    // Start progress polling thread
    this->progressThread_ = QThread::create([this]() { this->progressPoll(); });
    this->progressThread_->start();

    // Prepare query parameters
    QMap<QString, QString> params;
    params["task_id"] = taskRef;
    params["session_id"] = this->GetSession()->GetSessionID();
    params["uuid"] = vmUuid;

    // Download file with progress tracking
    QString tmpFile = this->filename_ + ".tmp";

    HttpClient httpClient;
    bool success = httpClient.getFile(
        targetHost,
        "/export",
        params,
        tmpFile,
        [this, vmName](qint64 bytes) {
            // Convert bytes to megabytes for display
            double mb = bytes / (1024.0 * 1024.0);
            this->SetDescription(tr("Downloading %1 (%2 MB)")
                                 .arg(vmName)
                                 .arg(mb, 0, 'f', 1));
        },
        [this]() -> bool {
            return this->IsCancelRequested();
        }
    );

    // Without this the progress thread would wait for ever (C# CA-11100)
    QString refusal;
    if (!success && !httpClient.WasAccepted())
    {
        try
        {
            this->destroyUnstartedTask(taskRef);
        } catch (const std::exception& e)
        {
            refusal = QString::fromUtf8(e.what());
        }
    }

    // Wait for progress thread to finish
    this->progressThread_->quit();
    this->progressThread_->wait();

    if (this->exception_.isEmpty())
        this->exception_ = refusal;

    // Check for errors
    if (!success)
    {
        QFile::remove(tmpFile);
        this->checkCancelled();

        // Diagnose failure type in priority order, matching C# ExportVmAction failure descriptions.
        // 1. VDI_IN_USE comes from the XenServer task that progressPoll() waits for.
        // 2. Disk full is detected at write-time by HttpClient.
        // 3. Any explicit exception from the progress-poll thread.
        // 4. Fall back to the raw HTTP/socket error.
        if (this->lastTaskFailure().value(0) == Failure::VDI_IN_USE)
        {
            this->SetDescription(tr("Export failed: a virtual disk is in use by another operation"));
            this->setError(this->exception_);
        } else if (httpClient.IsDiskFull())
        {
            this->SetDescription(tr("Export failed: the target disk is full"));
            this->setError(tr("The target disk is full."));
        } else if (!this->exception_.isEmpty())
        {
            this->SetDescription(tr("Export failed"));
            this->setError(this->exception_);
        } else
        {
            this->SetDescription(tr("Export failed"));
            this->setError(httpClient.lastError());
        }

        this->setState(OperationState::Failed);
        return;
    }

    if (this->IsCancelRequested())
    {
        QFile::remove(tmpFile);
        this->cancelRun();
    }

    // The download can end normally although the export failed, with an incomplete file
    if (!this->exception_.isEmpty())
    {
        QFile::remove(tmpFile);
        this->SetDescription(tr("Export failed"));
        this->setError(this->exception_);
        this->setState(OperationState::Failed);
        return;
    }

    // Verify file if requested (ports Export.verify() from C# CommandLib/export.cs)
    if (this->verify_)
    {
        this->SetDescription(tr("Verifying export..."));
        this->SetPercentComplete(50);

        const QFileInfo tmpInfo(tmpFile);
        if (!tmpInfo.exists() || tmpInfo.size() == 0)
        {
            QFile::remove(tmpFile);
            this->setError(tr("Export verification failed: file is empty or missing"));
            this->setState(OperationState::Failed);
            return;
        }

        const XvaVerifyResult result = XvaVerifier::Verify(
            tmpFile,
            [this]() -> bool { return this->IsCancelRequested(); },
            [this, &tmpInfo](qint64 bytesVerified) {
                // Estimate progress from 50% to 95% proportional to bytes
                const qint64 total = tmpInfo.size();
                if (total > 0)
                {
                    const int pct = 50 + static_cast<int>(45.0 * bytesVerified / total);
                    this->SetPercentComplete(qMin(pct, 95));
                }
            });

        if (result.errorType == XvaVerifyResult::ErrorType::Cancelled)
        {
            QFile::remove(tmpFile);
            this->setState(OperationState::Cancelled);
            return;
        }

        if (!result.success)
        {
            QFile::remove(tmpFile);

            // Match C# failure descriptions from ExportVmAction.cs
            if (result.errorType == XvaVerifyResult::ErrorType::HeaderChecksum)
                this->SetDescription(tr("Export verification failed: header checksum error"));
            else if (result.errorType == XvaVerifyResult::ErrorType::BlockChecksum)
                this->SetDescription(tr("Export verification failed: block checksum error"));
            else
                this->SetDescription(tr("Export verification failed"));

            this->setError(result.errorMessage);
            this->setState(OperationState::Failed);
            return;
        }

        this->SetPercentComplete(95);
    }

    // Rename temp file to final name
    if (QFile::exists(this->filename_))
        QFile::remove(this->filename_);
    
    if (!QFile::rename(tmpFile, this->filename_))
    {
        // The export itself is complete, so don't throw it away
        this->SetDescription(tr("Export could not be renamed"));
        this->setError(tr("The VM was exported, but the file could not be renamed to '%1'. The complete export was kept as '%2'.")
                           .arg(QDir::toNativeSeparators(this->filename_), QDir::toNativeSeparators(tmpFile)));
        this->setState(OperationState::Failed);
        return;
    }

    this->SetDescription(tr("Export successful"));
    this->SetPercentComplete(100);
    this->setState(OperationState::Completed);
}
