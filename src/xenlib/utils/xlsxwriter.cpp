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

#include "xlsxwriter.h"
#include <QDataStream>
#include <QLocale>
#include <QRegularExpression>
#include <QXmlStreamWriter>

namespace
{
    const int kMaxCellLength = 32767;  // limits of Excel
    const int kMaxSheetNameLength = 31;
    const char* const kMain = "http://schemas.openxmlformats.org/spreadsheetml/2006/main";
    const char* const kRelationships = "http://schemas.openxmlformats.org/officeDocument/2006/relationships";

    quint32 crc32(const QByteArray& data)
    {
        quint32 crc = 0xffffffff;
        for (const char byte : data)
        {
            crc ^= static_cast<quint8>(byte);
            for (int bit = 0; bit < 8; ++bit)
                crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320 : 0);
        }
        return ~crc;
    }

    //! A ZIP archive whose files aren't compressed
    class ZipArchive
    {
        public:
            void Add(const QByteArray& name, const QByteArray& content)
            {
                const quint32 offset = static_cast<quint32>(this->m_files.size());
                const quint32 crc = crc32(content);
                QByteArray header;
                {
                    QDataStream stream(&header, QIODevice::WriteOnly);
                    stream.setByteOrder(QDataStream::LittleEndian);
                    // Version 2.0, UTF-8 names, not compressed, 1980-01-01 00:00
                    stream << quint16(20) << quint16(0x0800) << quint16(0) << quint16(0) << quint16(0x0021)
                           << crc << quint32(content.size()) << quint32(content.size()) << quint16(name.size()) << quint16(0);
                }
                this->m_files += QByteArray("PK\x03\x04", 4) + header + name + content;

                QByteArray attributes;
                {
                    QDataStream stream(&attributes, QIODevice::WriteOnly);
                    stream.setByteOrder(QDataStream::LittleEndian);
                    stream << quint16(0) << quint16(0) << quint16(0) << quint32(0) << offset;
                }
                this->m_directory += QByteArray("PK\x01\x02\x14\x00", 6) + header + attributes + name;
                ++this->m_count;
            }

            QByteArray Finish() const
            {
                QByteArray end;
                {
                    QDataStream stream(&end, QIODevice::WriteOnly);
                    stream.setByteOrder(QDataStream::LittleEndian);
                    stream << quint16(0) << quint16(0) << this->m_count << this->m_count
                           << quint32(this->m_directory.size()) << quint32(this->m_files.size()) << quint16(0);
                }
                return this->m_files + this->m_directory + QByteArray("PK\x05\x06", 4) + end;
            }

        private:
            QByteArray m_files;
            QByteArray m_directory;
            quint16 m_count = 0;
    };

    QString columnName(int column)
    {
        QString name;
        for (int i = column + 1; i > 0; i = (i - 1) / 26)
            name.prepend(QChar('A' + (i - 1) % 26));
        return name;
    }

    const QByteArray kXmlHeader = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n";
}

QString XlsxWriter::validText(const QString& text)
{
    // XML can't contain other control characters, not even escaped
    static const QRegularExpression invalid(QStringLiteral("[\\x{00}-\\x{08}\\x{0B}\\x{0C}\\x{0E}-\\x{1F}\\x{FFFE}\\x{FFFF}]"));
    return QString(text).remove(invalid).left(kMaxCellLength);
}

QStringList XlsxWriter::sheetNames() const
{
    static const QRegularExpression invalid(QStringLiteral("[\\[\\]:*?/\\\\]"));
    QStringList names;
    for (const Sheet& sheet : this->m_sheets)
    {
        const QString base = validText(sheet.Name).replace(invalid, " ").trimmed().left(kMaxSheetNameLength);
        QString name = base.isEmpty() ? QStringLiteral("Sheet") : base;
        for (int i = 2; names.contains(name, Qt::CaseInsensitive); ++i)
        {
            const QString suffix = QStringLiteral(" (%1)").arg(i);
            name = base.left(kMaxSheetNameLength - suffix.size()) + suffix;
        }
        names.append(name);
    }
    return names;
}

QByteArray XlsxWriter::sheetXml(const Sheet& sheet)
{
    QList<int> widths;
    for (const QStringList& row : sheet.Rows)
    {
        for (int column = 0; column < row.size(); ++column)
        {
            if (column >= widths.size())
                widths.append(8);
            widths[column] = qBound(widths.at(column), static_cast<int>(row.at(column).size()) + 2, 60);
        }
    }

    QByteArray xml = kXmlHeader;
    QXmlStreamWriter writer(&xml);
    writer.writeStartElement("worksheet");
    writer.writeDefaultNamespace(kMain);
    writer.writeStartElement("sheetViews");
    writer.writeStartElement("sheetView");
    writer.writeAttribute("workbookViewId", "0");
    writer.writeEmptyElement("pane"); // The header stays in view
    writer.writeAttribute("ySplit", "1");
    writer.writeAttribute("topLeftCell", "A2");
    writer.writeAttribute("activePane", "bottomLeft");
    writer.writeAttribute("state", "frozen");
    writer.writeEndElement();
    writer.writeEndElement();
    if (!widths.isEmpty())
    {
        writer.writeStartElement("cols");
        for (int column = 0; column < widths.size(); ++column)
        {
            writer.writeEmptyElement("col");
            writer.writeAttribute("min", QString::number(column + 1));
            writer.writeAttribute("max", QString::number(column + 1));
            writer.writeAttribute("width", QString::number(widths.at(column)));
            writer.writeAttribute("customWidth", "1");
        }
        writer.writeEndElement();
    }
    writer.writeStartElement("sheetData");
    for (int row = 0; row < sheet.Rows.size(); ++row)
    {
        writer.writeStartElement("row");
        writer.writeAttribute("r", QString::number(row + 1));
        const QStringList& cells = sheet.Rows.at(row);
        for (int column = 0; column < cells.size(); ++column)
        {
            if (cells.at(column).isEmpty())
                continue;
            writer.writeStartElement("c");
            writer.writeAttribute("r", columnName(column) + QString::number(row + 1));
            if (row == 0)
                writer.writeAttribute("s", "1");
            bool isNumber = false;
            const double number = row > 0 && sheet.NumericColumns.contains(column) ? QLocale::c().toDouble(cells.at(column), &isNumber) : 0;
            if (isNumber && qIsFinite(number))
            {
                writer.writeTextElement("v", QString::number(number, 'g', 15));
            } else
            {
                writer.writeAttribute("t", "inlineStr");
                writer.writeStartElement("is");
                writer.writeStartElement("t");
                writer.writeAttribute("xml:space", "preserve");
                writer.writeCharacters(validText(cells.at(column)));
                writer.writeEndElement();
                writer.writeEndElement();
            }
            writer.writeEndElement();
        }
        writer.writeEndElement();
    }
    writer.writeEndElement();
    writer.writeEndElement();
    return xml;
}

QByteArray XlsxWriter::ToByteArray() const
{
    const QString types = QStringLiteral("http://schemas.openxmlformats.org/package/2006/content-types");
    const QString packageRelationships = QStringLiteral("http://schemas.openxmlformats.org/package/2006/relationships");
    const QString contentType = QStringLiteral("application/vnd.openxmlformats-officedocument.spreadsheetml.%1+xml");
    const QStringList names = this->sheetNames();
    ZipArchive archive;

    {
        QByteArray xml = kXmlHeader;
        QXmlStreamWriter writer(&xml);
        writer.writeStartElement("Types");
        writer.writeDefaultNamespace(types);
        writer.writeEmptyElement("Default");
        writer.writeAttribute("Extension", "rels");
        writer.writeAttribute("ContentType", "application/vnd.openxmlformats-package.relationships+xml");
        auto part = [&writer](const QString& path, const QString& type)
        {
            writer.writeEmptyElement("Override");
            writer.writeAttribute("PartName", path);
            writer.writeAttribute("ContentType", type);
        };
        part("/xl/workbook.xml", contentType.arg("sheet.main"));
        part("/xl/styles.xml", contentType.arg("styles"));
        for (int i = 1; i <= names.size(); ++i)
            part(QStringLiteral("/xl/worksheets/sheet%1.xml").arg(i), contentType.arg("worksheet"));
        writer.writeEndElement();
        archive.Add("[Content_Types].xml", xml);
    }

    auto relationships = [&packageRelationships](const QList<QPair<QString, QString>>& targets)
    {
        QByteArray xml = kXmlHeader;
        QXmlStreamWriter writer(&xml);
        writer.writeStartElement("Relationships");
        writer.writeDefaultNamespace(packageRelationships);
        for (int i = 0; i < targets.size(); ++i)
        {
            writer.writeEmptyElement("Relationship");
            writer.writeAttribute("Id", QStringLiteral("rId%1").arg(i + 1));
            writer.writeAttribute("Type", QString(kRelationships) + "/" + targets.at(i).first);
            writer.writeAttribute("Target", targets.at(i).second);
        }
        writer.writeEndElement();
        return xml;
    };
    archive.Add("_rels/.rels", relationships({{"officeDocument", "xl/workbook.xml"}}));

    QList<QPair<QString, QString>> parts;
    {
        QByteArray xml = kXmlHeader;
        QXmlStreamWriter writer(&xml);
        writer.writeStartElement("workbook");
        writer.writeDefaultNamespace(kMain);
        writer.writeNamespace(kRelationships, "r");
        writer.writeStartElement("sheets");
        for (int i = 1; i <= names.size(); ++i)
        {
            writer.writeEmptyElement("sheet");
            writer.writeAttribute("name", names.at(i - 1));
            writer.writeAttribute("sheetId", QString::number(i));
            writer.writeAttribute(kRelationships, "id", QStringLiteral("rId%1").arg(i));
            parts.append(qMakePair(QStringLiteral("worksheet"), QStringLiteral("worksheets/sheet%1.xml").arg(i)));
        }
        writer.writeEndElement();
        writer.writeEndElement();
        archive.Add("xl/workbook.xml", xml);
    }
    parts.append(qMakePair(QStringLiteral("styles"), QStringLiteral("styles.xml")));
    archive.Add("xl/_rels/workbook.xml.rels", relationships(parts));

    // Style 1 is the bold one
    archive.Add("xl/styles.xml", kXmlHeader + "<styleSheet xmlns=\"" + kMain + "\">"
        "<fonts count=\"2\"><font><sz val=\"11\"/><name val=\"Calibri\"/></font><font><b/><sz val=\"11\"/><name val=\"Calibri\"/></font></fonts>"
        "<fills count=\"2\"><fill><patternFill patternType=\"none\"/></fill><fill><patternFill patternType=\"gray125\"/></fill></fills>"
        "<borders count=\"1\"><border><left/><right/><top/><bottom/><diagonal/></border></borders>"
        "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs>"
        "<cellXfs count=\"2\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\"/>"
        "<xf numFmtId=\"0\" fontId=\"1\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyFont=\"1\"/></cellXfs></styleSheet>");

    for (int i = 1; i <= this->m_sheets.size(); ++i)
        archive.Add("xl/worksheets/sheet" + QByteArray::number(i) + ".xml", sheetXml(this->m_sheets.at(i - 1)));
    return archive.Finish();
}
