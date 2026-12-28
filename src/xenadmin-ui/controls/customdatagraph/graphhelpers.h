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

#ifndef CUSTOMDATAGRAPH_GRAPHHELPERS_H
#define CUSTOMDATAGRAPH_GRAPHHELPERS_H

#include "datasourceitem.h"
#include <QList>
#include <QString>
#include <QVariantMap>

class XenObject;

namespace CustomDataGraph
{
    class DesignedGraph
    {
        public:
            QString DisplayName;
            QList<DataSourceItem> DataSourceItems;

            bool IsSame(const DesignedGraph& other) const;
            bool operator==(const DesignedGraph& other) const;
    };

    //! What the values of a data source are, and what makes them bytes, percent, seconds and so on
    struct GraphUnit
    {
        QString Name;
        double Factor = 1.0;

        //! C# DataSet; units is what the server says, and may be unknown
        static GraphUnit For(const QString& id, const QString& units);
        //! The unit that suits values up to max: divides them by divisor
        QString Scale(double max, double* divisor) const;
    };

    class DataSourceItemList
    {
        public:
            static QList<DataSourceItem> BuildList(XenObject* xenObject, const QList<QVariantMap>& dataSources);
            static QString GetFriendlyDataSourceName(const QString& name, XenObject* xenObject);

            //! The data source with the total memory if this one is the free memory, else empty
            static QString GetTotalMemoryId(const QString& id);
            //! Total memory isn't drawn; it is the end of the axis of the used memory (C# DataSet.Hide)
            static bool IsTotalMemory(const QString& id);
    };
}

#endif // CUSTOMDATAGRAPH_GRAPHHELPERS_H
