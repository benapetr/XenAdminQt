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

#ifndef OPERATIONMANAGER_H
#define OPERATIONMANAGER_H

#include <QObject>
#include <QPointer>
#include <QDateTime>
#include <QList>
#include <atomic>

#include <xen/asyncoperation.h>

class MeddlingActionManager;

class OperationManager : public QObject
{
    Q_OBJECT

    public:
        //! The oldest finished records are dropped beyond this many (C# HistoryPage.MAX_HISTORY_ITEM)
        static constexpr int MaxRecords = 1000;

        struct OperationRecord
        {
            quint64 id = 0; //!< Never reused, unlike the record's address
            QPointer<AsyncOperation> operation;
            QString title;
            QString description;
            QString errorMessage;
            QString shortErrorMessage;
            QString location; //!< The server it runs on; kept because the operation is usually deleted when it is done
            int progress = 0;
            AsyncOperation::OperationState state = AsyncOperation::NotStarted;
            QDateTime started;
            QDateTime finished;

            //! Succeeded, failed or cancelled (C# ActionBase.IsCompleted), or never going to run anymore
            bool IsFinished() const;
        };

        static OperationManager* instance();
        ~OperationManager() override;

        const QList<OperationRecord*>& GetRecords() const;

        //! The record with this id, or nullptr if it was removed. Records can be removed at any time by
        //! new operations, so keep the id rather than the pointer when returning to the event loop.
        OperationRecord* FindRecord(quint64 id) const;

        //! Add the operation to the history, unless it suppresses that. Can be called on any thread;
        //! the records themselves are only changed on this object's thread.
        void RegisterOperation(AsyncOperation* operation);

        /**
         * Remove a record from the operation history.
         * C# Equivalent: ConnectionsManager.History.Remove()
         * @param record The record to remove
         */
        void RemoveRecord(OperationRecord* record);

        /**
         * Remove multiple records from the operation history.
         * C# Equivalent: ConnectionsManager.History.RemoveAll()
         * @param records The records to remove
         */
        void RemoveRecords(const QList<OperationRecord*>& records);

        // Cleanup for shutdown - removes UUIDs from all task.other_config
        void PrepareAllOperationsForRestart();

        // Task rehydration manager accessor
        MeddlingActionManager* GetMeddlingActionManager() const;

    signals:
        void recordAdded(OperationManager::OperationRecord* record);
        void recordUpdated(OperationManager::OperationRecord* record);
        void recordRemoved(OperationManager::OperationRecord* record);

        // Equivalent to C# ActionBase.NewAction event
        void newOperation(AsyncOperation* operation);
        void statusMessage(const QString& message, int timeoutMs);

    private:
        explicit OperationManager(QObject* parent = nullptr);
        void connectOperationSignals(AsyncOperation* operation, quint64 recordId);
        void addRecord(OperationRecord* record);
        void removeOldestRecord();
        void updateRecordState(OperationRecord* record, AsyncOperation::OperationState state);
        void updateRecordProgress(OperationRecord* record, int percent);
        void updateRecordTitle(OperationRecord* record, const QString& title);
        void updateRecordDescription(OperationRecord* record, const QString& description);
        void updateRecordLocation(OperationRecord* record, const QString& location);
        void updateRecordError(OperationRecord* record, const QString& error);

        static OperationManager* s_instance;
        QList<OperationRecord*> m_records;
        std::atomic<quint64> m_lastRecordId{0};
        MeddlingActionManager* m_rehydrationManager;
};

#endif // OPERATIONMANAGER_H
