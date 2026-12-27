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

#include "vhdfile.h"
#include <QFile>
#include <QtEndian>

namespace
{
    const qint64 kSector = 512;
    const qint64 kFooterSize = 512;
    const int kHeaderSize = 1024;
    const quint32 kFixedDisk = 2;
    const quint32 kUnusedBlock = 0xffffffff;

    template <typename T> T number(const QByteArray& data, int offset)
    {
        return qFromBigEndian<T>(reinterpret_cast<const uchar*>(data.constData()) + offset);
    }
}

bool VhdFile::IsComplete(const QString& fileName)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly) || file.size() < kFooterSize)
        return false;

    const qint64 dataEnd = file.size() - kFooterSize;
    if (!file.seek(dataEnd))
        return false;
    const QByteArray footer = file.read(kFooterSize);
    if (footer.size() != kFooterSize || !footer.startsWith("conectix"))
        return false;
    if (number<quint32>(footer, 60) == kFixedDisk)
        return number<quint64>(footer, 48) == quint64(dataEnd);

    // The other kinds start with a copy of the footer, and have a table that says where each block is
    if (!file.seek(0) || file.read(kFooterSize) != footer || !file.seek(qint64(number<quint64>(footer, 16))))
        return false;
    const QByteArray header = file.read(kHeaderSize);
    if (header.size() != kHeaderSize || !header.startsWith("cxsparse"))
        return false;
    const quint64 tableOffset = number<quint64>(header, 16);
    const qint64 tableSize = qint64(number<quint32>(header, 28)) * 4;
    const qint64 blockSize = number<quint32>(header, 32);
    if (tableOffset > quint64(dataEnd) || tableSize > dataEnd - qint64(tableOffset) || !file.seek(qint64(tableOffset)))
        return false;
    const QByteArray table = file.read(tableSize);
    if (table.size() != tableSize)
        return false;

    // In front of each block is a bitmap with one bit for each of its sectors, filled up to whole sectors
    const qint64 bitmapBytes = (blockSize / kSector + 7) / 8;
    const qint64 storedSize = (bitmapBytes + kSector - 1) / kSector * kSector + blockSize;
    for (int i = 0; i < table.size(); i += 4)
    {
        const quint32 sector = number<quint32>(table, i);
        if (sector != kUnusedBlock && qint64(sector) * kSector + storedSize > dataEnd)
            return false;
    }
    return true;
}

qint64 VhdFile::VirtualSize(const QString& fileName)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly) || file.size() < kFooterSize || !file.seek(file.size() - kFooterSize))
        return 0;
    const QByteArray footer = file.read(kFooterSize);
    if (footer.size() != kFooterSize || !footer.startsWith("conectix"))
        return 0;
    return qint64(number<quint64>(footer, 48)); // The current size; the one before it is that of the original disk
}
