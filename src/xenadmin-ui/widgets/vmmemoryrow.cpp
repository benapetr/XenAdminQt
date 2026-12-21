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

#include "vmmemoryrow.h"
#include "ui_vmmemoryrow.h"
#include "../iconmanager.h"
#include <QPainter>
#include <QFontMetrics>
#include <QResizeEvent>
#include <QToolButton>

VMMemoryRow::VMMemoryRow(const QList<QSharedPointer<VM>>& vms, bool expanded, QWidget* parent)
    : QWidget(parent), m_vms(vms), m_expanded(expanded), ui(new Ui::VMMemoryRow)
{
    this->ui->setupUi(this);
    this->ui->memoryControls->SetVMs(vms);
    QSizePolicy policy = this->ui->expandButton->sizePolicy();
    policy.setRetainSizeWhenHidden(true);
    this->ui->expandButton->setMinimumWidth(this->fontMetrics().horizontalAdvance(tr("Show all")) + 20);
    this->ui->expandButton->setSizePolicy(policy);
    this->ui->namesPanel->installEventFilter(this);
    connect(this->ui->expandButton, &QToolButton::clicked, this, [this]()
    {
        this->m_expanded = !this->m_expanded;
        this->updateHeader();
    });
    for (const auto& vm : vms)
    {
        if (vm)
            connect(vm.data(), &XenObject::DataChanged, this, &VMMemoryRow::updateHeader);
    }
    this->updateHeader();
}

VMMemoryRow::~VMMemoryRow()
{
    this->UnregisterHandlers();
    delete this->ui;
}

int VMMemoryRow::layoutNames(QPainter* painter) const
{
    const QFontMetrics metrics(this->font());
    const int rowHeight = qMax(16, metrics.height()) + 4;
    const int available = qMax(1, this->ui->namesPanel->width());
    int x = 0;
    int row = 0;
    for (int i = 0; i < this->m_vms.size(); ++i)
    {
        const auto vm = this->m_vms.at(i);
        if (!vm || !vm->IsValid())
            continue;
        const QString text = vm->GetName() + (i + 1 < this->m_vms.size() ? QStringLiteral(",") : QString());
        const int width = qMin(available, 20 + metrics.horizontalAdvance(text) + 10);
        if (x > 0 && x + width > available)
        {
            ++row;
            x = 0;
        }
        if (painter && (this->m_expanded || row == 0))
        {
            const int y = row * rowHeight;
            IconManager::instance().GetIconForVM(vm.data()).paint(painter, QRect(x, y + (rowHeight - 16) / 2, 16, 16));
            const QRect label(x + 20, y, qMax(0, width - 20), rowHeight);
            painter->drawText(label, Qt::AlignLeft | Qt::AlignVCenter,
                              metrics.elidedText(text, Qt::ElideRight, label.width()));
        }
        x += width;
    }
    return row + 1;
}

void VMMemoryRow::updateHeader()
{
    if (this->m_updatingHeader)
        return;
    this->m_updatingHeader = true;
    const int rows = this->layoutNames();
    const int rowHeight = qMax(16, this->fontMetrics().height()) + 4;
    this->ui->namesPanel->setFixedHeight(rowHeight * (this->m_expanded ? rows : 1));
    this->ui->expandButton->setText(this->m_expanded ? tr("Hide") : tr("Show all"));
    this->ui->expandButton->setVisible(rows > 1);
    QStringList names;
    for (const auto& vm : this->m_vms)
        if (vm)
            names.append(vm->GetName());
    this->ui->namesPanel->setToolTip(names.join(QStringLiteral("\n")));
    this->ui->namesPanel->update();
    this->m_updatingHeader = false;
}

bool VMMemoryRow::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == this->ui->namesPanel)
    {
        if (event->type() == QEvent::Paint)
        {
            QPainter painter(this->ui->namesPanel);
            painter.setFont(this->font());
            painter.setPen(this->palette().color(QPalette::WindowText));
            this->layoutNames(&painter);
            return true;
        }
        if (event->type() == QEvent::Resize)
            this->updateHeader();
    }
    return QWidget::eventFilter(watched, event);
}

void VMMemoryRow::UnregisterHandlers()
{
    this->ui->memoryControls->UnregisterHandlers();
}
