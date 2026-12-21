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

#include "ballooningwizard.h"
#include "ui_ballooningwizard.h"
#include "ballooningdialog.h"
#include "../iconmanager.h"
#include <QListWidget>
#include <QMessageBox>
#include <QKeyEvent>
#include <QPushButton>

BallooningWizard::BallooningWizard(const QList<QSharedPointer<VM>>& vms, QWidget* parent)
    : QWizard(parent), ui(new Ui::BallooningWizard), m_vms(vms)
{
    this->ui->setupUi(this);
    for (const auto& vm : vms)
    {
        if (!vm)
            continue;
        auto* item = new QListWidgetItem(IconManager::instance().GetIconForVM(vm.data()), vm->GetName(), this->ui->vmList);
        item->setData(Qt::UserRole, vm->OpaqueRef());
        item->setCheckState(Qt::Checked);
    }
    connect(this->ui->selectAllButton, &QPushButton::clicked, this, [this]()
    {
        for (int i = 0; i < this->ui->vmList->count(); ++i)
            this->ui->vmList->item(i)->setCheckState(Qt::Checked);
    });
    connect(this->ui->clearAllButton, &QPushButton::clicked, this, [this]()
    {
        for (int i = 0; i < this->ui->vmList->count(); ++i)
            this->ui->vmList->item(i)->setCheckState(Qt::Unchecked);
    });
    auto updateButtons = [this]()
    {
        const int checked = this->selectedVMs().size();
        this->ui->selectAllButton->setEnabled(checked < this->ui->vmList->count());
        this->ui->clearAllButton->setEnabled(checked > 0);
        if (this->currentId() == 0)
            this->button(QWizard::NextButton)->setEnabled(checked > 0);
    };
    connect(this->ui->vmList, &QListWidget::itemChanged, this, updateButtons);
    connect(this, &QWizard::currentIdChanged, this, updateButtons);
    updateButtons();
}

BallooningWizard::~BallooningWizard()
{
    delete this->ui;
}

QList<QSharedPointer<VM>> BallooningWizard::selectedVMs() const
{
    QList<QSharedPointer<VM>> selected;
    for (int i = 0; i < this->ui->vmList->count(); ++i)
    {
        const auto* item = this->ui->vmList->item(i);
        if (item->checkState() != Qt::Checked)
            continue;
        for (const auto& vm : this->m_vms)
            if (vm && vm->OpaqueRef() == item->data(Qt::UserRole).toString())
                selected.append(vm);
    }
    return selected;
}

bool BallooningWizard::validateCurrentPage()
{
    const auto selected = this->selectedVMs();
    if (selected.isEmpty())
        return false;
    for (const auto& vm : selected)
    {
        if (!vm || !vm->CanEditMemory())
        {
            QMessageBox::warning(this, tr("Memory Settings"), tr("A selected VM can no longer be edited. Reopen the memory editor."));
            return false;
        }
    }
    return QWizard::validateCurrentPage();
}

void BallooningWizard::initializePage(int id)
{
    if (id == 1)
    {
        delete this->m_editor;
        this->m_editor = new BallooningDialog(this->selectedVMs(), this->ui->memoryPage);
        this->m_editor->SetEmbedded();
        this->m_editor->installEventFilter(this);
        this->ui->memoryLayout->addWidget(this->m_editor);
        this->m_editor->show();
    }
    QWizard::initializePage(id);
}

void BallooningWizard::accept()
{
    if (this->m_editor && this->validateCurrentPage() && this->m_editor->ApplyChanges())
        QWizard::accept();
}

bool BallooningWizard::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == this->m_editor && event->type() == QEvent::KeyPress &&
        static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape)
    {
        this->reject();
        return true;
    }
    return QWizard::eventFilter(watched, event);
}
