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

#ifndef RESOURCEREPORT_H
#define RESOURCEREPORT_H

#include "../xenlib_global.h"
#include <QByteArray>
#include <QCoreApplication>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <functional>

class PGPU;
class SR;
class XenConnection;

/**
 * @brief Lists the servers, networks, storage, disks, VMs and GPUs of a pool, with their current load
 *
 * C# Equivalent: the Compose*Data() functions of XenAdmin.Actions.ExportResourceReportAction
 */
class XENLIB_EXPORT ResourceReport
{
    Q_DECLARE_TR_FUNCTIONS(ResourceReport)

    public:
        struct Table
        {
            QString Title;
            QStringList Headers;
            QSet<int> NumericColumns;
            QList<QStringList> Rows;
        };

        //! Value of a metric ("host" or "vm", UUID, name); NaN if there is none
        using MetricSource = std::function<double(const QString& type, const QString& uuid, const QString& metric)>;
        //! Called before each table with the share that is done; the report stays incomplete if it returns false
        using ProgressCallback = std::function<bool(int percent)>;

        ResourceReport(XenConnection* connection, const MetricSource& metrics, bool showHiddenObjects);

        bool Collect(const ProgressCallback& progress = nullptr);
        const QList<Table>& Tables() const { return this->m_tables; }
        QByteArray ToCsv() const;
        QByteArray ToXlsx() const;

    private:
        Table servers() const;
        Table networks() const;
        Table storage() const;
        Table virtualDisks() const;
        Table virtualMachines() const;
        Table gpus() const;

        QString cpuUsage(const QString& type, const QString& uuid, qint64 count) const;
        static QString memoryUsage(double used, double total);
        static QString storageSize(const SR& sr);

        XenConnection* m_connection;
        MetricSource m_metrics;
        bool m_showHiddenObjects;
        QString m_poolName;
        QString m_poolUuid;
        QList<Table> m_tables;
};

#endif // RESOURCEREPORT_H
