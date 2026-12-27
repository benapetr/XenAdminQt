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

#ifndef TARHEADER_H
#define TARHEADER_H

#include "../xenlib_global.h"
#include <QByteArray>
#include <QString>

class QIODevice;

//! What comes in front of each file in a tar archive, such as an OVA
class XENLIB_EXPORT TarHeader
{
    public:
        enum Result { Entry, EndOfArchive, Damaged };

        static const int BLOCK_SIZE = 512;

        QString Name;
        qint64 Size = 0;

        //! Reads up to the content of the next file. Knows the extensions of GNU tar and of POSIX (pax) for long names and big files.
        Result Read(QIODevice& archive);

        //! The header for a file of any size; more than one block if the name is long
        static QByteArray Create(const QString& name, qint64 size);

        //! What has to follow a file so that it ends with a whole block
        static int PaddingAfter(qint64 size) { return int((BLOCK_SIZE - size % BLOCK_SIZE) % BLOCK_SIZE); }
};

#endif // TARHEADER_H
