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

#include "importfile.h"
#include "vhdfile.h"
#include "../ovf/tarheader.h"
#include <QFile>

ImportFile::Format ImportFile::Detect(const QString& fileName)
{
    const QString name = fileName.toLower();
    const bool isOva = name.endsWith(".ova") || name.endsWith(".ova.gz");
    const bool isXva = name.endsWith(".xva") || name.endsWith(".xva.gz");

    QFile file(fileName);
    if (file.open(QIODevice::ReadOnly))
    {
        const QByteArray start = file.peek(16);
        if (start.startsWith("\x1f\x8b"))
        {
            if (isXva)
                return CompressedXva;
            if (isOva)
                return CompressedOva;
        }

        // Disks come before archives: a fixed VHD starts with the first sector of the disk, which can be anything
        if (VhdFile::VirtualSize(fileName) > 0 || start.startsWith("conectix"))
            return Vhd;
        if (start.startsWith("KDMV"))
            return Vmdk;
        if (start.startsWith("<?xml") || start.startsWith("<Envelope") || start.startsWith("\xef\xbb\xbf<?xml"))
            return Ovf;

        // The archives of XenServer have no "ustar" mark, but every header has a checksum
        TarHeader header;
        if (header.Read(file) == TarHeader::Entry)
            return isOva ? Ova : Xva;
    }

    if (isXva)
        return Xva;
    if (isOva)
        return Ova;
    if (name.endsWith(".ovf"))
        return Ovf;
    if (name.endsWith(".vhd"))
        return Vhd;
    if (name.endsWith(".vmdk"))
        return Vmdk;
    return Unknown;
}
