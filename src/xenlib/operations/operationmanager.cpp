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

#include <QDebug>
#include <QCoreApplication>
#include <QThread>
#include <QUuid>
#include <QMetaType>
#include <utility>
#include "operationmanager.h"
#include "xenlib/xen/actions/meddlingaction.h"
#include "xenlib/xen/actions/meddlingactionmanager.h"
#include "xenlib/xen/network/connection.h"

namespace
{
    QString locationOf(const AsyncOperation* operation)
    {
        const XenConnection* connection = operation->GetConnection();
        return connection ? connection->GetHostname() : QString();
    }
}

OperationManager* OperationManager::s_instance = nullptr;

bool OperationManager::OperationRecord::IsFinished() const
{
    return this->operation.isNull() || (this->state != AsyncOperation::NotStarted && this->state != AsyncOperation::Running);
}

OperationManager::OperationManager(QObject* parent) : QObject(parent), m_rehydrationManager(new MeddlingActionManager(this))
{
    // Required for queued cross-thread delivery of AsyncOperation::stateChanged on Qt5.
    qRegisterMetaType<AsyncOperation::OperationState>("AsyncOperation::OperationState");

    // Connect rehydration manager's meddlingOperationCreated signal
    connect(this->m_rehydrationManager, &MeddlingActionManager::meddlingOperationCreated, this, &OperationManager::RegisterOperation);
}

OperationManager* OperationManager::instance()
{
    if (!s_instance)
    {
        QObject* parent = QCoreApplication::instance();
        s_instance = new OperationManager(parent);
    }
    return s_instance;
}

OperationManager::~OperationManager()
{
    for (auto* record : std::as_const(this->m_records))
        delete record;
    this->m_records.clear();
}

const QList<OperationManager::OperationRecord*>& OperationManager::GetRecords() const
{
    return this->m_records;
}

OperationManager::OperationRecord* OperationManager::FindRecord(quint64 id) const
{
    // Updates are mostly for recent operations
    for (int i = int(this->m_records.size()) - 1; i >= 0; --i)
    {
        if (this->m_records.at(i)->id == id)
            return this->m_records.at(i);
    }
    return nullptr;
}

MeddlingActionManager* OperationManager::GetMeddlingActionManager() const
{
    return this->m_rehydrationManager;
}

void OperationManager::RegisterOperation(AsyncOperation* operation)
{
    // Honor SuppressHistory flag (C# ActionBase.SuppressHistory)
    if (!operation || operation->SuppressHistory())
        return;

    // Operations that run others create them on their worker thread. Those register only once,
    // from their constructor, so they need no look at the records, which belong to our thread.
    const bool isOurThread = QThread::currentThread() == this->thread();
    if (isOurThread)
    {
        // Already registered? The records' guarded pointers are cleared when an operation is destroyed,
        // so a new operation at the same address is not mistaken for the old one.
        for (const OperationRecord* record : std::as_const(this->m_records))
        {
            if (record->operation == operation)
                return;
        }
    }

    // Assign UUID to operation if not already set (for task rehydration)
    if (operation->GetOperationUUID().isEmpty())
    {
        QString uuid = QUuid::createUuid().toString(QUuid::WithoutBraces);
        operation->SetOperationUUID(uuid);
    }

    OperationRecord* record = new OperationRecord();
    record->id = ++this->m_lastRecordId;
    record->operation = operation;
    record->title = operation->GetTitle();
    record->description = operation->GetDescription();
    record->location = locationOf(operation);
    record->progress = operation->GetPercentComplete();
    record->state = operation->GetState();
    record->started = QDateTime::currentDateTime();

    this->connectOperationSignals(operation, record->id);

    // From another thread the signals above are queued too, so they arrive after the record is added
    if (isOurThread)
        this->addRecord(record);
    else
        QMetaObject::invokeMethod(this, [this, record]() { this->addRecord(record); }, Qt::QueuedConnection);
}

void OperationManager::addRecord(OperationRecord* record)
{
    // C# HistoryPage.Action_NewAction
    while (this->m_records.size() >= MaxRecords)
        this->removeOldestRecord();
    this->m_records.append(record);

    // Emit new operation signal (C# ActionBase.NewAction equivalent)
    if (record->operation)
        emit newOperation(record->operation);
    emit recordAdded(record);
}

void OperationManager::removeOldestRecord()
{
    // C# drops the oldest one even if it is still running. Skip those: the warning on exit, disconnecting
    // and the HA and AD tabs find running operations here.
    for (OperationRecord* record : std::as_const(this->m_records))
    {
        if (record->IsFinished())
        {
            this->RemoveRecord(record);
            return;
        }
    }
    this->RemoveRecord(this->m_records.first());
}

void OperationManager::connectOperationSignals(AsyncOperation* operation, quint64 recordId)
{
    // The record may be gone by the time a queued signal arrives, so look it up; the update methods accept nullptr
    connect(operation, &AsyncOperation::stateChanged, this, [this, recordId](AsyncOperation::OperationState state) { updateRecordState(this->FindRecord(recordId), state); });
    connect(operation, &AsyncOperation::progressChanged, this, [this, recordId](int percent) { updateRecordProgress(this->FindRecord(recordId), percent); });
    connect(operation, &AsyncOperation::titleChanged, this, [this, recordId](const QString& title) { updateRecordTitle(this->FindRecord(recordId), title); });
    connect(operation, &AsyncOperation::descriptionChanged, this, [this, recordId](const QString& description) { updateRecordDescription(this->FindRecord(recordId), description); });
    connect(operation, &AsyncOperation::failed, this, [this, recordId](const QString& error) { updateRecordError(this->FindRecord(recordId), error); });
    // Many operations set their connection after our record is made. Read it on the thread that runs the
    // operation, because the operation may be gone by the time a queued signal arrives.
    connect(operation, &AsyncOperation::started, operation, [this, operation, recordId]()
    {
        const QString location = locationOf(operation);
        QMetaObject::invokeMethod(this, [this, recordId, location]() { updateRecordLocation(this->FindRecord(recordId), location); });
    }, Qt::DirectConnection);
    connect(operation, &QObject::destroyed, this, [this, recordId]()
    {
        OperationRecord* record = this->FindRecord(recordId);
        if (!record)
            return;
        record->operation = nullptr;
        emit recordUpdated(record);
    });
}

void OperationManager::updateRecordState(OperationRecord* record, AsyncOperation::OperationState state)
{
    if (!record)
        return;

    record->state = state;
    if (state == AsyncOperation::Completed ||
        state == AsyncOperation::Cancelled ||
        state == AsyncOperation::Failed)
    {
        record->finished = QDateTime::currentDateTime();
    }

    emit this->recordUpdated(record);
}

void OperationManager::updateRecordProgress(OperationRecord* record, int percent)
{
    if (!record)
        return;

    record->progress = percent;
    emit this->recordUpdated(record);
}

void OperationManager::updateRecordTitle(OperationRecord* record, const QString& title)
{
    if (!record)
        return;

    record->title = title;
    emit this->recordUpdated(record);
}

void OperationManager::updateRecordDescription(OperationRecord* record, const QString& description)
{
    if (!record)
        return;

    record->description = description;
    emit this->recordUpdated(record);
}

void OperationManager::updateRecordLocation(OperationRecord* record, const QString& location)
{
    if (!record || location.isEmpty() || record->location == location)
        return;

    record->location = location;
    emit this->recordUpdated(record);
}

void OperationManager::updateRecordError(OperationRecord* record, const QString& error)
{
    if (!record)
        return;

    record->errorMessage = error;
    if (record->operation)
        record->shortErrorMessage = record->operation->GetShortErrorMessage();
    else
        record->shortErrorMessage.clear();

    const QString displayError = record->shortErrorMessage.isEmpty() ? record->errorMessage : record->shortErrorMessage;
    if (!displayError.isEmpty())
        emit this->statusMessage(QString("%1 failed: %2").arg(record->title, displayError), 10000);

    emit this->recordUpdated(record);
}

void OperationManager::RemoveRecord(OperationRecord* record)
{
    // C# Equivalent: ConnectionsManager.History.Remove()
    // Later signals of its operation find no record and are ignored
    if (!record || !this->m_records.removeOne(record))
        return;

    // Emit signal before deleting
    emit recordRemoved(record);

    // Delete the record
    delete record;
}

void OperationManager::RemoveRecords(const QList<OperationRecord*>& records)
{
    // C# Equivalent: ConnectionsManager.History.RemoveAll()
    for (auto* record : records)
    {
        this->RemoveRecord(record);
    }
}

// Cleanup for shutdown - removes UUIDs from all task.other_config
// Matches C# MainWindow.OnClosing() calling PrepareForEventReloadAfterRestart()
void OperationManager::PrepareAllOperationsForRestart()
{
    qDebug() << "OperationManager::prepareAllOperationsForRestart: Cleaning up" << this->m_records.count() << "operations";

    for (OperationRecord* record : this->m_records)
    {
        if (record && record->operation)
        {
            record->operation->PrepareForEventReloadAfterRestart();
        }
    }
}
