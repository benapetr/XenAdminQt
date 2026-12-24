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

#ifndef XLSXWRITER_H
#define XLSXWRITER_H

#include "../xenlib_global.h"
#include <QByteArray>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

/**
 * @brief Makes a simple Excel workbook (.xlsx): sheets of text and numbers with a bold first row
 *
 * There is no formatting, no formulas and no compression, so it needs nothing but Qt. Text always stays text, also
 * when it looks like a formula.
 */
class XENLIB_EXPORT XlsxWriter
{
    public:
        struct Sheet
        {
            QString Name;
            QList<QStringList> Rows;    //!< the first one is the header
            QSet<int> NumericColumns;   //!< cells that are numbers are written as such in these
        };

        void AddSheet(const Sheet& sheet) { this->m_sheets.append(sheet); }
        QByteArray ToByteArray() const;

    private:
        static QByteArray sheetXml(const Sheet& sheet);
        static QString validText(const QString& text);
        QStringList sheetNames() const;

        QList<Sheet> m_sheets;
};

#endif // XLSXWRITER_H
