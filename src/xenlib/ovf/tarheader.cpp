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

#include "tarheader.h"
#include <QIODevice>
#include <cstring>

namespace
{
    const int kSizeOffset = 124;
    const int kSizeLength = 12;
    const int kChecksumOffset = 148;
    const int kChecksumLength = 8;
    const int kTypeOffset = 156;
    const int kMaxNameLength = 100;
    const qint64 kMaxExtensionSize = 1024 * 1024;

    QByteArray text(const QByteArray& block, int offset, int length)
    {
        return QByteArray(block.constData() + offset, int(qstrnlen(block.constData() + offset, uint(length))));
    }

    //! -1 if it isn't a number
    qint64 number(const QByteArray& block, int offset, int length)
    {
        // 8 GiB and more don't fit in the octal digits; such a size is stored as a binary number with the first bit set
        if (uchar(block.at(offset)) & 0x80)
        {
            quint64 value = uchar(block.at(offset)) & 0x7f;
            for (int i = 1; i < length; ++i)
            {
                if (value >> 55)
                    return -1;
                value = (value << 8) | uchar(block.at(offset + i));
            }
            return qint64(value);
        }
        const QByteArray digits = text(block, offset, length).trimmed();
        if (digits.isEmpty())
            return 0;
        bool ok = false;
        const qint64 value = digits.toLongLong(&ok, 8);
        return ok ? value : -1;
    }

    quint32 checksum(const QByteArray& block)
    {
        quint32 sum = 0;
        for (int i = 0; i < block.size(); ++i)
            sum += i >= kChecksumOffset && i < kChecksumOffset + kChecksumLength ? uchar(' ') : uchar(block.at(i));
        return sum;
    }

    QByteArray createBlock(const QByteArray& name, qint64 size, char type)
    {
        QByteArray block(TarHeader::BLOCK_SIZE, '\0');
        const auto put = [&block](int offset, const QByteArray& value) { std::memcpy(block.data() + offset, value.constData(), size_t(value.size())); };
        put(0, name.left(kMaxNameLength));
        put(100, "0000644"); // mode
        put(108, "0000000"); // uid
        put(116, "0000000"); // gid
        if (size < (1LL << 33))
        {
            put(kSizeOffset, QByteArray::number(size, 8).rightJustified(kSizeLength - 1, '0'));
        } else
        {
            block[kSizeOffset] = char(0x80);
            for (int i = 0; i < 8; ++i)
                block[kSizeOffset + kSizeLength - 1 - i] = char(size >> (8 * i));
        }
        put(136, "00000000000"); // mtime
        block[kTypeOffset] = type;
        put(257, "ustar  ");
        put(kChecksumOffset, QByteArray::number(checksum(block), 8).rightJustified(6, '0') + QByteArray("\0 ", 2));
        return block;
    }
}

TarHeader::Result TarHeader::Read(QIODevice& archive)
{
    QString longName;
    qint64 longSize = -1;
    while (true)
    {
        const QByteArray block = archive.read(BLOCK_SIZE);
        if (block.isEmpty() || block == QByteArray(BLOCK_SIZE, '\0'))
            return EndOfArchive;
        if (block.size() != BLOCK_SIZE || number(block, kChecksumOffset, kChecksumLength) != checksum(block))
            return Damaged;
        this->Size = number(block, kSizeOffset, kSizeLength);
        if (this->Size < 0)
            return Damaged;

        const char type = block.at(kTypeOffset);
        if (type == 'L' || type == 'K' || type == 'x' || type == 'g')
        {
            // Not a file, but something about the next one
            if (this->Size > kMaxExtensionSize)
                return Damaged;
            const QByteArray data = archive.read(this->Size);
            if (data.size() != this->Size || archive.read(PaddingAfter(this->Size)).size() != PaddingAfter(this->Size))
                return Damaged;
            if (type == 'L')
                longName = QString::fromUtf8(data.constData()); // Ends with a zero
            for (int at = 0; type == 'x' && at < data.size();)
            {
                // "length key=value\n", where the length is that of the whole line
                const int space = data.indexOf(' ', at);
                const int length = space < 0 ? 0 : data.mid(at, space - at).toInt();
                const int equals = data.indexOf('=', at);
                if (length <= 0 || length > data.size() - at || equals < space || equals >= at + length)
                    return Damaged;
                const QByteArray key = data.mid(space + 1, equals - space - 1);
                const QByteArray value = data.mid(equals + 1, at + length - equals - 2);
                bool ok = true;
                if (key == "path")
                    longName = QString::fromUtf8(value);
                else if (key == "size")
                    longSize = value.toLongLong(&ok);
                if (!ok || longSize < -1)
                    return Damaged;
                at += length;
            }
            continue;
        }

        this->Name = QString::fromUtf8(text(block, 0, kMaxNameLength));
        if (block.mid(257, 6) == QByteArray("ustar\0", 6)) // GNU tar has other things there
        {
            const QString prefix = QString::fromUtf8(text(block, 345, 155));
            if (!prefix.isEmpty())
                this->Name = prefix + '/' + this->Name;
        }
        if (!longName.isEmpty())
            this->Name = longName;
        if (longSize >= 0)
            this->Size = longSize;
        return Entry;
    }
}

QByteArray TarHeader::Create(const QString& name, qint64 size)
{
    const QByteArray utf8 = name.toUtf8();
    QByteArray header;
    if (utf8.size() > kMaxNameLength)
    {
        const QByteArray data = utf8 + '\0';
        header = createBlock("././@LongLink", data.size(), 'L') + data + QByteArray(PaddingAfter(data.size()), '\0');
    }
    return header + createBlock(utf8, size, '0');
}
