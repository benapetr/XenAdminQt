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

#include "usagebardelegate.h"
#include "progressbardelegate.h"
#include <QApplication>
#include <QPainter>

namespace
{
    constexpr int MARGIN = 4; // Left of the bar. The text brings its own
}

QVariant UsageBarDelegate::Percent(qint64 used, qint64 size)
{
    return size > 0 ? QVariant(qBound(0, qRound(used * 100.0 / size), 100)) : QVariant();
}

void UsageBarDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const
{
    QStyleOptionViewItem cell(option);
    this->initStyleOption(&cell, index);
    const QStyle* style = cell.widget ? cell.widget->style() : QApplication::style();
    style->drawPrimitive(QStyle::PE_PanelItemViewItem, &cell, painter, cell.widget); // The background, if selected

    const QVariant percent = index.data(PercentRole);
    if (percent.isValid())
    {
        painter->save();
        painter->setClipRect(option.rect);
        if (!(option.state & QStyle::State_Enabled))
            painter->setOpacity(0.5);
        const QRect bar(option.rect.left() + MARGIN, option.rect.center().y() - ProgressBarDelegate::BAR_HEIGHT / 2, ProgressBarDelegate::BAR_WIDTH, ProgressBarDelegate::BAR_HEIGHT);
        ProgressBarDelegate::DrawBar(painter, bar, percent.toInt());
        painter->restore();
    }

    cell.rect.setLeft(cell.rect.left() + MARGIN + ProgressBarDelegate::BAR_WIDTH);
    if (cell.rect.width() > 0)
        style->drawControl(QStyle::CE_ItemViewItem, &cell, painter, cell.widget);
}

QSize UsageBarDelegate::sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const
{
    return QStyledItemDelegate::sizeHint(option, index) + QSize(MARGIN + ProgressBarDelegate::BAR_WIDTH, 0);
}
