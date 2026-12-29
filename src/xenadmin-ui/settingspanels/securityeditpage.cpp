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

#include "securityeditpage.h"
#include "ui_securityeditpage.h"
#include "xenlib/xen/actions/pool/setssllegacyaction.h"
#include "xenlib/xen/pool.h"
#include "xenlib/xencache.h"
#include <QDebug>

SecurityEditPage::SecurityEditPage(QWidget* parent) : IEditPage(parent), ui(new Ui::SecurityEditPage), m_isHost_(false)
{
    this->ui->setupUi(this);

    connect(this->ui->radioButtonTLS, &QRadioButton::toggled, this, &SecurityEditPage::onRadioButtonChanged);
    connect(this->ui->radioButtonSSL, &QRadioButton::toggled, this, &SecurityEditPage::onRadioButtonChanged);
}

SecurityEditPage::~SecurityEditPage()
{
    delete this->ui;
}

QString SecurityEditPage::GetText() const
{
    return tr("Security");
}

QString SecurityEditPage::GetSubText() const
{
    return this->ui->radioButtonTLS->isChecked() 
        ? tr("TLS verification enabled") 
        : tr("SSL legacy protocol");
}

QIcon SecurityEditPage::GetImage() const
{
    return QIcon(":/icons/padlock.png");
}

void SecurityEditPage::SetXenObject(QSharedPointer<XenObject> object,
                                    const QVariantMap& objectDataBefore,
                                    const QVariantMap& objectDataCopy)
{
    Q_UNUSED(objectDataBefore);
    Q_UNUSED(objectDataCopy);
    this->m_object = object;
    this->m_poolRef_.clear();
    this->m_isHost_ = (!object.isNull() && object->GetObjectType() == XenObjectType::Host);

    const QSharedPointer<Pool> pool = !object.isNull() && object->GetCache() ? object->GetCache()->GetPoolOfOne() : QSharedPointer<Pool>();
    if (!pool.isNull())
        this->m_poolRef_ = pool->OpaqueRef();

    // Adjust text for host vs pool
    if (this->m_isHost_)
    {
        this->ui->labelRubric->setText(tr("The security mode of this server determines which SSL/TLS protocol versions can be used to connect to this server."));
        this->ui->labelDisruption->setText(tr("Changing this setting will require all hosts in the pool to restart their management services. This will cause temporary connection disruption."));
    } else
    {
        this->ui->labelRubric->setText(tr("The security mode of this pool determines which SSL/TLS protocol versions can be used to connect to servers in this pool."));
        this->ui->labelDisruption->setText(tr("Changing this setting will require all hosts in the pool to restart their management services. This will cause temporary connection disruption."));
    }

    this->m_sslLegacy = !pool.isNull() && pool->SSLLegacy();
    if (this->m_sslLegacy)
    {
        this->ui->radioButtonSSL->setChecked(true);
    } else
    {
        this->ui->radioButtonTLS->setChecked(true);
    }

    this->updateWarningVisibility();
}

AsyncOperation* SecurityEditPage::SaveSettings()
{
    bool enableSslLegacy = this->ui->radioButtonSSL->isChecked();
    
    QSharedPointer<Pool> pool = this->connection()->GetCache()->ResolveObject<Pool>(this->m_poolRef_);
    if (!pool || !pool->IsValid())
    {
        qWarning() << "SecurityEditPage::SaveSettings: Invalid pool" << this->m_poolRef_;
        return nullptr;
    }
    
    return new SetSslLegacyAction(
        pool,
        enableSslLegacy,
        this
    );
}

bool SecurityEditPage::HasChanged() const
{
    return this->ui->radioButtonSSL->isChecked() != this->m_sslLegacy;
}

bool SecurityEditPage::IsValidToSave() const
{
    return true;
}

void SecurityEditPage::ShowLocalValidationMessages()
{
    // No validation needed
}

void SecurityEditPage::HideLocalValidationMessages()
{
    // No validation needed
}

void SecurityEditPage::Cleanup()
{
    // Nothing to clean up
}

void SecurityEditPage::onRadioButtonChanged()
{
    this->updateWarningVisibility();
}

void SecurityEditPage::updateWarningVisibility()
{
    // Show warning only if settings have changed
    bool showWarning = this->HasChanged();
    this->ui->labelDisruption->setVisible(showWarning);
    this->ui->pictureBoxDisruption->setVisible(showWarning);
}
