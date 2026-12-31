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

#include "drconfiguredialog.h"
#include "ui_drconfiguredialog.h"
#include "../iconmanager.h"
#include "xenlib/utils/misc.h"
#include "xenlib/xen/actions/dr/dractions.h"
#include "xenlib/xen/network/connection.h"
#include "xenlib/xen/pool.h"
#include "xenlib/xen/sr.h"
#include "xenlib/xen/vdi.h"
#include "xenlib/xencache.h"
#include "xenlib/xensearch/common.h"
#include <QHeaderView>
#include <QPushButton>

DRConfigureDialog::DRConfigureDialog(QSharedPointer<Pool> pool, QWidget* parent)
    : QDialog(parent), ui(new Ui::DRConfigureDialog), m_pool(pool)
{
    this->ui->setupUi(this);
    this->setWindowTitle(tr("Configure DR on '%1'").arg(pool->GetName()));
    this->ui->srTable->setColumnCount(4);
    this->ui->srTable->setHorizontalHeaderLabels({tr("Name"), tr("Description"), tr("Type"), tr("Available")});
    this->ui->srTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    this->ui->srTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    this->ui->srTable->verticalHeader()->setVisible(false);
    connect(this->ui->srTable, &QTableWidget::itemChanged, this, &DRConfigureDialog::updateNote);
    connect(this->ui->buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(this->ui->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    this->updateNote();

    this->m_check = new DrGetSupportedSrsAction(pool->GetConnection());
    connect(this->m_check, &AsyncOperation::ended, this, [this, check = this->m_check.data()]()
    {
        this->populate(check->GetSrRefs());
        if (check->IsFailed())
            this->ui->labelNote->setText(check->GetErrorMessage());
    }, Qt::QueuedConnection);
    connect(this->m_check, &AsyncOperation::ended, this->m_check, &QObject::deleteLater, Qt::QueuedConnection);
    this->m_check->RunAsync();
}

DRConfigureDialog::~DRConfigureDialog()
{
    if (this->m_check)
        this->m_check->Cancel();
    delete this->ui;
}

void DRConfigureDialog::populate(const QStringList& srRefs)
{
    XenCache* cache = this->m_pool->GetConnection()->GetCache();
    for (const QSharedPointer<VDI>& vdi : cache->GetAll<VDI>(XenObjectType::VDI))
    {
        if (vdi && vdi->GetType() == "metadata" && vdi->MetadataOfPoolRef() == this->m_pool->OpaqueRef() && !this->m_enabledSrs.contains(vdi->SRRef()))
            this->m_enabledSrs.append(vdi->SRRef());
    }

    for (const QString& ref : srRefs)
    {
        const QSharedPointer<SR> sr = cache->ResolveObject<SR>(ref);
        if (!sr)
            continue;
        const int row = this->ui->srTable->rowCount();
        this->ui->srTable->insertRow(row);
        auto* name = new QTableWidgetItem(IconManager::instance().GetIconForSR(sr.data()), sr->GetName());
        name->setData(Qt::UserRole, ref);
        name->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
        name->setCheckState(this->m_enabledSrs.contains(ref) ? Qt::Checked : Qt::Unchecked);
        this->ui->srTable->setItem(row, 0, name);
        this->ui->srTable->setItem(row, 1, new QTableWidgetItem(sr->GetDescription()));
        this->ui->srTable->setItem(row, 2, new QTableWidgetItem(XenSearch::PropertyAccessors::EnumDisplayName(XenSearch::PropertyNames::sr_type, sr->GetType())));
        this->ui->srTable->setItem(row, 3, new QTableWidgetItem(Misc::FormatSize(sr->FreeSpace())));
    }
    this->ui->progressBar->hide();
    this->m_populated = true;
    this->updateNote();
}

void DRConfigureDialog::updateNote()
{
    int checked = 0;
    for (int row = 0; row < this->ui->srTable->rowCount(); ++row)
        checked += this->ui->srTable->item(row, 0) && this->ui->srTable->item(row, 0)->checkState() == Qt::Checked;

    QString note;
    if (this->m_populated && this->ui->srTable->rowCount() == 0)
        note = tr("There is no storage in this pool that supports disaster recovery. It takes a shared LVM storage repository on iSCSI or Fibre Channel that is attached to all servers.");
    else if (checked > MAX_SRS)
        note = tr("You have selected too many SRs. You can only select up to %1 SRs to store the VM configuration data.").arg(MAX_SRS);
    else if (checked == 0 && !this->m_enabledSrs.isEmpty())
        note = tr("You have not selected any SRs. Because no VM configuration data will be stored anywhere in the pool, it will not be possible to recover VMs or vApps from this pool in the event of a disaster.");
    else
        note = tr("DR configuration is not complete until storage mirroring has been set up and the selected SRs are being replicated.");
    this->ui->labelNote->setText(note);
    this->ui->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(this->m_populated && checked <= MAX_SRS);
}

QStringList DRConfigureDialog::changedSrs(bool enabled) const
{
    QStringList result;
    for (int row = 0; row < this->ui->srTable->rowCount(); ++row)
    {
        const QTableWidgetItem* item = this->ui->srTable->item(row, 0);
        const QString ref = item->data(Qt::UserRole).toString();
        if ((item->checkState() == Qt::Checked) == enabled && this->m_enabledSrs.contains(ref) != enabled)
            result.append(ref);
    }
    return result;
}
