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

#ifndef EXPORTRESOURCEREPORTACTION_H
#define EXPORTRESOURCEREPORTACTION_H

#include "../../asyncoperation.h"
#include <QHash>
#include <QMap>

/**
 * @brief Writes a report on the resources of a pool to a file
 *
 * C# Equivalent: XenAdmin.Actions.ExportResourceReportAction. That one writes an .xls file with Microsoft's report
 * viewer; this one writes an .xlsx file.
 */
class XENLIB_EXPORT ExportResourceReportAction : public AsyncOperation
{
    Q_OBJECT

    public:
        enum class Format
        {
            Xlsx,
            Csv
        };

        ExportResourceReportAction(XenConnection* connection, const QString& fileName, Format format, bool showHiddenObjects,
                                   QObject* parent = nullptr);

        QString FileName() const { return this->m_fileName; }

    protected:
        void run() override;

    private:
        //! Asks all servers for their current load at the same time. Those that don't answer have no load in the report.
        void fetchMetrics();

        QString m_fileName;
        Format m_format;
        bool m_showHiddenObjects;
        QHash<QString, QMap<QString, double>> m_metrics; //!< "host:uuid" or "vm:uuid" -> metric -> value
};

#endif // EXPORTRESOURCEREPORTACTION_H
