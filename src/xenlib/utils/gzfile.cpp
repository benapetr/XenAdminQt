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

#include "gzfile.h"
#include <QCoreApplication>
#include <QFile>

#ifndef XENADMIN_NO_ZLIB
#include <zlib.h>
#endif

bool GzFile::Decompress(const QString& source, const QString& destination, const std::function<bool(int)>& progress, QString& error)
{
    error.clear();
#ifdef XENADMIN_NO_ZLIB
    Q_UNUSED(source);
    Q_UNUSED(destination);
    Q_UNUSED(progress);
    error = QCoreApplication::translate("GzFile", "Gzip decompression support is not available in this build.");
    return false;
#else
    const qint64 compressedSize = QFile(source).size();
    gzFile gz = gzopen(QFile::encodeName(source).constData(), "rb");
    if (!gz)
    {
        error = QCoreApplication::translate("GzFile", "Cannot open compressed file: %1").arg(source);
        return false;
    }

    QFile out(destination);
    if (!out.open(QIODevice::WriteOnly))
    {
        gzclose(gz);
        error = QCoreApplication::translate("GzFile", "Cannot create output file %1: %2").arg(destination, out.errorString());
        return false;
    }

    QByteArray buffer(64 * 1024, '\0');
    bool cancelled = false;
    while (error.isEmpty())
    {
        // gzoffset() is the position in the compressed file
        cancelled = progress && !progress(compressedSize > 0 ? int(qBound(qint64(0), qint64(gzoffset(gz)) * 99 / compressedSize, qint64(99))) : 0);
        if (cancelled)
            break;

        const int count = gzread(gz, buffer.data(), unsigned(buffer.size()));
        if (count > 0)
        {
            if (out.write(buffer.constData(), count) != count)
                error = QCoreApplication::translate("GzFile", "Cannot write file %1: %2").arg(destination, out.errorString());
            continue;
        }

        // If the file ends too early this is not an error of gzread(), only of gzerror()
        int code = Z_OK;
        const char* message = gzerror(gz, &code);
        if (count < 0 || (code != Z_OK && code != Z_STREAM_END))
            error = QCoreApplication::translate("GzFile", "Decompression error: %1").arg(QString::fromLocal8Bit(message));
        else if (!out.flush())
            error = QCoreApplication::translate("GzFile", "Cannot write file %1: %2").arg(destination, out.errorString());
        break;
    }
    if (gzclose(gz) != Z_OK && error.isEmpty() && !cancelled)
        error = QCoreApplication::translate("GzFile", "The compressed file is damaged: %1").arg(source);
    out.close();

    if (!cancelled && error.isEmpty())
        return true;
    out.remove();
    return false;
#endif
}
