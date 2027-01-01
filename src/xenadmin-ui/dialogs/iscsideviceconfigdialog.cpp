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

#include "iscsideviceconfigdialog.h"
#include "ui_iscsideviceconfigdialog.h"
#include "actionprogressdialog.h"
#include "xenlib/utils/misc.h"
#include <QPushButton>
#include <QSignalBlocker>

IscsiDeviceConfigDialog::IscsiDeviceConfigDialog(XenConnection* connection, QWidget* parent)
    : QDialog(parent), ui(new Ui::IscsiDeviceConfigDialog), m_connection(connection)
{
    this->ui->setupUi(this);
    connect(this->ui->targetLineEdit, &QLineEdit::textChanged, this, &IscsiDeviceConfigDialog::onTargetChanged);
    connect(this->ui->chapCheckBox, &QCheckBox::toggled, this, &IscsiDeviceConfigDialog::onTargetChanged);
    connect(this->ui->userLineEdit, &QLineEdit::textChanged, this, &IscsiDeviceConfigDialog::onTargetChanged);
    connect(this->ui->passwordLineEdit, &QLineEdit::textChanged, this, &IscsiDeviceConfigDialog::onTargetChanged);
    connect(this->ui->scanButton, &QPushButton::clicked, this, &IscsiDeviceConfigDialog::scanIqns);
    connect(this->ui->iqnComboBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &IscsiDeviceConfigDialog::scanLuns);
    connect(this->ui->lunComboBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &IscsiDeviceConfigDialog::updateButtons);
    connect(this->ui->buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(this->ui->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    this->onTargetChanged();
}

IscsiDeviceConfigDialog::~IscsiDeviceConfigDialog()
{
    delete this->ui;
}

IscsiTarget IscsiDeviceConfigDialog::target() const
{
    IscsiTarget target;
    if (!IscsiTarget::Parse(this->ui->targetLineEdit->text(), target.host, target.port))
        target.host.clear();
    if (this->ui->chapCheckBox->isChecked())
    {
        target.chapUsername = this->ui->userLineEdit->text().trimmed();
        target.chapPassword = this->ui->passwordLineEdit->text();
    }
    return target;
}

void IscsiDeviceConfigDialog::updateButtons()
{
    const bool chap = this->ui->chapCheckBox->isChecked();
    this->ui->userLineEdit->setEnabled(chap);
    this->ui->passwordLineEdit->setEnabled(chap);
    this->ui->iqnComboBox->setEnabled(!this->m_iqns.isEmpty());
    this->ui->lunComboBox->setEnabled(!this->m_luns.isEmpty());
    this->ui->scanButton->setEnabled(!this->target().host.isEmpty() && (!chap || !this->target().chapUsername.isEmpty()));
    this->ui->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(this->ui->lunComboBox->currentIndex() > 0);
}

void IscsiDeviceConfigDialog::onTargetChanged()
{
    // What was found belongs to the old target
    const QSignalBlocker iqnBlocker(this->ui->iqnComboBox);
    const QSignalBlocker lunBlocker(this->ui->lunComboBox);
    this->m_iqns.clear();
    this->m_luns.clear();
    this->ui->iqnComboBox->clear();
    this->ui->lunComboBox->clear();
    this->updateButtons();
}

void IscsiDeviceConfigDialog::scanIqns()
{
    this->onTargetChanged();
    auto* action = new IscsiPopulateIqnsAction(this->m_connection, this->target(), "lvmoiscsi");
    ActionProgressDialog(action, this).exec();
    if (action->IsCompleted())
        this->m_iqns = action->GetIqns();
    action->deleteLater();

    {
        const QSignalBlocker blocker(this->ui->iqnComboBox);
        if (!this->m_iqns.isEmpty())
            this->ui->iqnComboBox->addItem(tr("Select target IQN"));
        for (const IscsiIqnInfo& iqn : this->m_iqns)
            this->ui->iqnComboBox->addItem(QString("%1 (%2:%3)").arg(iqn.targetIQN, iqn.ipAddress).arg(iqn.port));
    }
    this->updateButtons();
    if (this->m_iqns.size() == 1)
        this->ui->iqnComboBox->setCurrentIndex(1);
}

void IscsiDeviceConfigDialog::scanLuns()
{
    const QSignalBlocker blocker(this->ui->lunComboBox);
    this->m_luns.clear();
    this->ui->lunComboBox->clear();
    this->updateButtons();
    const int index = this->ui->iqnComboBox->currentIndex() - 1;
    if (index < 0)
        return;

    // The IQN can be at another address than the scanned one
    IscsiTarget target = this->target();
    target.host = this->m_iqns.at(index).ipAddress;
    target.port = this->m_iqns.at(index).port;
    auto* action = new IscsiPopulateLunsAction(this->m_connection, target, this->m_iqns.at(index).targetIQN, "lvmoiscsi");
    ActionProgressDialog(action, this).exec();
    if (action->IsCompleted())
    {
        this->m_luns = action->GetLuns();
    } else
    {
        // Selecting the IQN again is how to retry
        const QSignalBlocker iqnBlocker(this->ui->iqnComboBox);
        this->ui->iqnComboBox->setCurrentIndex(0);
    }
    action->deleteLater();

    if (!this->m_luns.isEmpty())
        this->ui->lunComboBox->addItem(tr("Select target LUN"));
    for (const IscsiLunInfo& lun : this->m_luns)
        this->ui->lunComboBox->addItem(DescribeLun(lun));
    if (this->m_luns.size() == 1)
        this->ui->lunComboBox->setCurrentIndex(1);
    this->updateButtons();
}

QString IscsiDeviceConfigDialog::DescribeLun(const IscsiLunInfo& lun)
{
    QString text = lun.lunId >= 0 ? tr("LUN %1").arg(lun.lunId) : tr("LUN");
    if (!lun.serial.isEmpty())
        text += QString(": %1").arg(lun.serial);
    if (lun.size >= 0)
        text += QString(": %1").arg(Misc::FormatSize(lun.size));
    if (!lun.vendor.isEmpty())
        text += QString(" (%1)").arg(lun.vendor);
    return text;
}

QVariantMap IscsiDeviceConfigDialog::GetDeviceConfig() const
{
    const int iqnIndex = this->ui->iqnComboBox->currentIndex() - 1;
    const int lunIndex = this->ui->lunComboBox->currentIndex() - 1;
    if (iqnIndex < 0 || lunIndex < 0)
        return QVariantMap();

    const IscsiIqnInfo& iqn = this->m_iqns.at(iqnIndex);
    QVariantMap config{{"target", iqn.ipAddress}, {"port", QString::number(iqn.port)},
                       {"targetIQN", iqn.targetIQN}, {"SCSIid", this->m_luns.at(lunIndex).scsiId}};
    const IscsiTarget target = this->target();
    if (!target.chapUsername.isEmpty())
    {
        config["chapuser"] = target.chapUsername;
        config["chappassword"] = target.chapPassword;
    }
    return config;
}
