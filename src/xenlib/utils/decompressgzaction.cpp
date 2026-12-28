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

#include "decompressgzaction.h"
#include "gzfile.h"

#include <QFileInfo>

DecompressGzAction::DecompressGzAction(const QString& sourceGzPath,
                                       const QString& destPath,
                                       QObject* parent)
    : AsyncOperation(tr("Decompress"),
                     tr("Decompressing %1...").arg(QFileInfo(sourceGzPath).fileName()),
                     parent)
    , m_sourceGzPath(sourceGzPath)
    , m_destPath(destPath)
{
}

void DecompressGzAction::run()
{
    this->SetCanCancel(true);
    this->setDescriptionSafe(tr("Decompressing %1...").arg(QFileInfo(this->m_sourceGzPath).fileName()));

    QString error;
    const bool ok = GzFile::Decompress(this->m_sourceGzPath, this->m_destPath, [this](int percent)
    {
        this->setPercentCompleteSafe(percent);
        return !this->IsCancelRequested();
    }, error);
    if (ok)
    {
        this->setPercentCompleteSafe(100);
        this->setState(Completed);
    } else if (error.isEmpty())
    {
        this->setState(Cancelled);
    } else
    {
        this->setError(error);
        this->setState(Failed);
    }
}
