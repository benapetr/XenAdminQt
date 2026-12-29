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

#ifndef CUSTOMDATAGRAPH_PALETTE_H
#define CUSTOMDATAGRAPH_PALETTE_H

#include <QColor>
#include <QHash>
#include <QString>
#include <QRegularExpression>

class XenObject;

namespace CustomDataGraph
{
    class Palette
    {
        public:
            static QColor GetColour(const QString& id);
            static void SetCustomColor(const QString& id, const QColor& color);
            static bool HasCustomColour(const QString& id);
            //! Reads the colours that were chosen for an object's data sources from the pool
            static void LoadCustomColors(XenObject* xmo);

            static QString GetColorKey(const QString& dataSourceName, XenObject* xmo);
            static QString GetLayoutKey(int index, XenObject* xmo);
            static QString GetGraphNameKey(int index, XenObject* xmo);
            static QString GetUuid(const QString& dataSourceName, XenObject* xmo);

            static const QRegularExpression OtherConfigUUIDRegex;

        private:
            static QHash<QString, QColor> s_customColors;
            static QColor DefaultColorFor(const QString& id);
    };
}

#endif // CUSTOMDATAGRAPH_PALETTE_H
