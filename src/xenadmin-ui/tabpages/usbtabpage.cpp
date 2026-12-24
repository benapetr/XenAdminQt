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

#include "usbtabpage.h"
#include "ui_usbtabpage.h"
#include "../dialogs/warningdialogs/warningdialog.h"
#include "xenlib/xen/actions/usb/setusbpassthroughaction.h"
#include "xenlib/xen/host.h"
#include "xenlib/xen/pusb.h"
#include "xenlib/xen/usbgroup.h"
#include "xenlib/xen/vm.h"
#include "xenlib/xen/vusb.h"
#include "xenlib/xencache.h"
#include <QHeaderView>
#include <QTimer>

namespace
{
    const int kDeviceRole = Qt::UserRole + 1;

    bool isAttached(const QSharedPointer<PUSB>& pusb)
    {
        const QSharedPointer<USBGroup> group = pusb->GetUSBGroup();
        return group && !group->GetVUSBRefs().isEmpty();
    }

    QString attachedVMName(const QSharedPointer<PUSB>& pusb)
    {
        const QSharedPointer<USBGroup> group = pusb->GetUSBGroup();
        const QList<QSharedPointer<VUSB>> vusbs = group ? group->GetVUSBs() : QList<QSharedPointer<VUSB>>();
        const QSharedPointer<VM> vm = vusbs.isEmpty() || !vusbs.first() ? QSharedPointer<VM>() : vusbs.first()->GetVM();
        return vm ? vm->GetName() : QString();
    }
}

UsbTabPage::UsbTabPage(QWidget* parent) : BaseTabPage(parent), ui(new Ui::UsbTabPage)
{
    this->ui->setupUi(this);
    QHeaderView* header = this->ui->usbTable->horizontalHeader();
    header->setSectionResizeMode(QHeaderView::ResizeToContents);
    header->setSectionResizeMode(1, QHeaderView::Stretch);

    connect(this->ui->usbTable, &QTableWidget::itemSelectionChanged, this, &UsbTabPage::updateButton);
    connect(this->ui->passthroughButton, &QPushButton::clicked, this, &UsbTabPage::togglePassthrough);
    this->updateButton();
}

UsbTabPage::~UsbTabPage()
{
    delete this->ui;
}

bool UsbTabPage::IsApplicableForObjectType(XenObjectType objectType) const
{
    return objectType == XenObjectType::Host;
}

void UsbTabPage::removeObject()
{
    if (this->m_connection && this->m_connection->GetCache())
        disconnect(this->m_connection->GetCache(), nullptr, this, nullptr);
}

void UsbTabPage::updateObject()
{
    if (this->m_connection && this->m_connection->GetCache())
        connect(this->m_connection->GetCache(), &XenCache::itemChanged, this, &UsbTabPage::onCacheItemChanged, Qt::UniqueConnection);
}

void UsbTabPage::onCacheItemChanged(XenConnection*, XenObjectType type, const QString& ref)
{
    const bool isOwnHost = type == XenObjectType::Host && this->m_object && ref == this->m_object->OpaqueRef();
    if (!isOwnHost && type != XenObjectType::PUSB && type != XenObjectType::USBGroup && type != XenObjectType::VUSB && type != XenObjectType::VM)
        return;
    if (this->m_refreshPending)
        return;

    // One change on the server arrives as several objects
    this->m_refreshPending = true;
    QTimer::singleShot(100, this, [this]()
    {
        this->m_refreshPending = false;
        this->refreshContent();
    });
}

void UsbTabPage::refreshContent()
{
    QTableWidget* table = this->ui->usbTable;
    const QSharedPointer<PUSB> selected = this->selectedDevice();
    const QString selectedRef = selected ? selected->OpaqueRef() : QString();

    {
        const QSignalBlocker blocker(table);
        table->setSortingEnabled(false);
        table->setRowCount(0);

        const QSharedPointer<Host> host = qSharedPointerDynamicCast<Host>(this->m_object);
        XenCache* cache = host ? host->GetCache() : nullptr;
        for (const QString& ref : cache ? host->PUSBRefs() : QStringList())
        {
            const QSharedPointer<PUSB> pusb = cache->ResolveObject<PUSB>(XenObjectType::PUSB, ref);
            if (!pusb)
                continue;

            const int row = table->rowCount();
            table->insertRow(row);
            QTableWidgetItem* location = new QTableWidgetItem(pusb->Path());
            location->setData(kDeviceRole, ref);
            table->setItem(row, 0, location);
            table->setItem(row, 1, new QTableWidgetItem(pusb->Description()));
            table->setItem(row, 2, new QTableWidgetItem(pusb->PassthroughEnabled() ? tr("Enabled") : tr("Disabled")));
            table->setItem(row, 3, new QTableWidgetItem(attachedVMName(pusb)));
        }
        table->setSortingEnabled(true);

        for (int row = 0; row < table->rowCount(); ++row)
        {
            if (table->item(row, 0)->data(kDeviceRole).toString() == selectedRef)
                table->selectRow(row);
        }
    }
    this->updateButton();
}

QSharedPointer<PUSB> UsbTabPage::selectedDevice() const
{
    const QList<QTableWidgetItem*> selected = this->ui->usbTable->selectedItems();
    XenCache* cache = this->m_object ? this->m_object->GetCache() : nullptr;
    if (selected.isEmpty() || !cache)
        return QSharedPointer<PUSB>();
    return cache->ResolveObject<PUSB>(XenObjectType::PUSB, this->ui->usbTable->item(selected.first()->row(), 0)->data(kDeviceRole).toString());
}

void UsbTabPage::updateButton()
{
    const QSharedPointer<PUSB> pusb = this->selectedDevice();
    const bool isEnabled = pusb && pusb->PassthroughEnabled();
    this->ui->passthroughButton->setText(isEnabled ? tr("&Disable pass-through") : tr("&Enable pass-through"));
    // Not while a VM has the device
    this->ui->passthroughButton->setEnabled(pusb && !(isEnabled && isAttached(pusb)));
}

void UsbTabPage::togglePassthrough()
{
    const QSharedPointer<PUSB> pusb = this->selectedDevice();
    if (!pusb)
        return;

    const bool enable = !pusb->PassthroughEnabled();
    const QString message = enable
        ? tr("Are you sure that you want to enable pass-through on this device? This will allow this device to be passed through to virtual machines.\n\n"
             "Plugging in untrustworthy USB devices to your computer may put your computer at risk. USB devices with modifiable behaviour should only be "
             "assigned to trustworthy guest VMs.")
        : tr("Are you sure that you want to disable pass-through on this device? This device will no longer be allowed to be passed through to virtual machines.");
    WarningDialog dialog(message, tr("USB"),
                         {{enable ? tr("&Yes, Enable pass-through") : tr("&Yes, Disable pass-through"), WarningDialog::Result::Yes},
                          {tr("&No"), WarningDialog::Result::No}}, this);
    dialog.exec();
    if (dialog.GetResult() != WarningDialog::Result::Yes)
        return;

    (new SetUsbPassthroughAction(pusb, enable))->RunAsync(true);
}
