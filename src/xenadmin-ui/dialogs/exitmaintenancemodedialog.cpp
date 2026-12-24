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

#include "exitmaintenancemodedialog.h"
#include "ui_exitmaintenancemodedialog.h"
#include "../iconmanager.h"
#include "xenlib/xen/host.h"
#include "xenlib/xen/vm.h"
#include "xenlib/xencache.h"
#include <QHeaderView>

ExitMaintenanceModeDialog::ExitMaintenanceModeDialog(const QSharedPointer<Host>& host, const QList<QSharedPointer<VM>>& vms, QWidget* parent)
    : QDialog(parent), ui(new Ui::ExitMaintenanceModeDialog), m_host(host), m_vms(vms)
{
    this->ui->setupUi(this);
    this->ui->blurbLabel->setText(this->ui->blurbLabel->text().arg(host->GetName()));
    this->ui->vmTree->header()->setStretchLastSection(true);
    this->ui->vmTree->header()->resizeSection(0, 260);

    connect(this->ui->restoreButton, &QPushButton::clicked, this, [this]()
    {
        this->m_restore = true;
        this->accept();
    });
    connect(this->ui->skipButton, &QPushButton::clicked, this, &QDialog::accept);
    connect(this->ui->cancelButton, &QPushButton::clicked, this, &QDialog::reject);
    if (XenCache* cache = host->GetCache())
    {
        connect(cache, &XenCache::itemChanged, this, [this](XenConnection*, XenObjectType type, const QString&)
        {
            if (type == XenObjectType::VM)
                this->buildList();
        });
    }
    this->buildList();
}

ExitMaintenanceModeDialog::~ExitMaintenanceModeDialog()
{
    delete this->ui;
}

QList<QSharedPointer<VM>> ExitMaintenanceModeDialog::VMsToRestore(const QSharedPointer<Host>& host)
{
    QList<QSharedPointer<VM>> result;
    for (const QSharedPointer<VM>& vm : host->GetHaltedEvacuatedVMs() + host->GetMigratedEvacuatedVMs() + host->GetSuspendedEvacuatedVMs())
    {
        if (vm->GetResidentOnRef() != host->OpaqueRef())
            result.append(vm);
    }
    return result;
}

void ExitMaintenanceModeDialog::buildList()
{
    this->ui->vmTree->clear();
    for (const QSharedPointer<VM>& vm : this->m_vms)
    {
        if (vm->IsRunning() && vm->GetResidentOnRef() == this->m_host->OpaqueRef())
            continue;
        const QSharedPointer<Host> location = vm->GetResidentOnHost();
        QTreeWidgetItem* item = new QTreeWidgetItem(this->ui->vmTree, {vm->GetName(), location ? location->GetName() : QString()});
        item->setIcon(0, IconManager::instance().GetIconForObject(vm));
    }
}
