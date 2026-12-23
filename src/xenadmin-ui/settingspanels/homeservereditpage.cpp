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

#include "homeservereditpage.h"
#include "ui_homeservereditpage.h"
#include "../controls/affinitypicker.h"
#include "xenlib/xen/network/connection.h"
#include "xenlib/xen/session.h"
#include "xenlib/xen/xenapi/xenapi_VM.h"
#include "xenlib/xencache.h"
#include "xenlib/xen/actions/delegatedasyncoperation.h"
#include "xenlib/xen/host.h"
#include "xenlib/xen/xenobject.h"
#include "iconmanager.h"
#include <QTableWidgetItem>

HomeServerEditPage::HomeServerEditPage(QWidget* parent) : IEditPage(parent), ui(new Ui::HomeServerEditPage)
{
    this->ui->setupUi(this);

    connect(this->ui->picker, &AffinityPicker::selectedAffinityChanged, this, &HomeServerEditPage::onSelectedAffinityChanged);
}

HomeServerEditPage::~HomeServerEditPage()
{
    delete this->ui;
}

QString HomeServerEditPage::GetText() const
{
    return tr("Home Server");
}

QString HomeServerEditPage::GetSubText() const
{
    if (!ui->picker->IsValidState())
        return tr("None defined");

    QString hostRef = ui->picker->GetSelectedAffinityRef();
    if (hostRef.isEmpty())
        return tr("None defined");

    if (connection())
    {
        QSharedPointer<Host> host = connection()->GetCache()->ResolveObject<Host>(hostRef);
        QString name = host ? host->GetName() : QString();
        if (!name.isEmpty())
            return name;
    }

    return tr("None defined");
}

QIcon HomeServerEditPage::GetImage() const
{
    if (connection())
    {
        QString hostRef = ui->picker->GetSelectedAffinityRef();
        if (!hostRef.isEmpty())
        {
            QSharedPointer<Host> host = connection()->GetCache()->ResolveObject<Host>(hostRef);
            if (host)
                return IconManager::instance().GetIconForHost(host.data());
        }
    }

    return IconManager::instance().GetConnectedIcon();
}

void HomeServerEditPage::SetXenObject(QSharedPointer<XenObject> object, const QVariantMap& objectDataBefore, const QVariantMap& objectDataCopy)
{
    Q_UNUSED(objectDataCopy);
    this->m_object = object;
    m_vmRef.clear();
    m_originalAffinityRef.clear();

    if (object.isNull() || object->GetObjectType() != XenObjectType::VM)
        return;

    m_vmRef = object->OpaqueRef();

    // Get VM's current affinity
    m_originalAffinityRef = objectDataBefore.value("affinity").toString();

    ui->picker->SetAutoSelectAffinity(false);
    ui->picker->SetAffinity(connection(), m_originalAffinityRef, QString());
}

AsyncOperation* HomeServerEditPage::SaveSettings()
{
    if (!HasChanged())
    {
        return nullptr;
    }

    // Determine new affinity
    QString newAffinityRef;
    QString selectedRef = ui->picker->GetSelectedAffinityRef();
    newAffinityRef = selectedRef.isEmpty() ? QString(XENOBJECT_NULL) : selectedRef;

    auto* op = new DelegatedAsyncOperation(
        m_connection,
        tr("Change Home Server"),
        tr("Setting VM home server..."),
        true,
        [vmRef = m_vmRef, affinityRef = newAffinityRef](DelegatedAsyncOperation* self) {
            XenAPI::Session* session = self->GetSession();
            if (!session || !session->IsLoggedIn())
                throw std::runtime_error("No valid session");
            XenAPI::VM::set_affinity(session, vmRef, affinityRef);
        },
        this);
    op->AddApiMethodToRoleCheck("VM.set_affinity");
    return op;
}

bool HomeServerEditPage::IsValidToSave() const
{
    return ui->picker->IsValidState();
}

void HomeServerEditPage::ShowLocalValidationMessages()
{
    // Could show message if static selected but no host chosen
}

void HomeServerEditPage::HideLocalValidationMessages()
{
    // Nothing to hide
}

void HomeServerEditPage::Cleanup()
{
    // Nothing to clean up
}

bool HomeServerEditPage::HasChanged() const
{
    QString currentAffinityRef = ui->picker->GetSelectedAffinityRef();
    if (currentAffinityRef.isEmpty())
        currentAffinityRef = XENOBJECT_NULL;

    QString origRef = m_originalAffinityRef;
    if (origRef.isEmpty() || origRef == XENOBJECT_NULL)
        origRef = XENOBJECT_NULL;

    return origRef != currentAffinityRef;
}

void HomeServerEditPage::onSelectedAffinityChanged()
{
    emit populated();
}
