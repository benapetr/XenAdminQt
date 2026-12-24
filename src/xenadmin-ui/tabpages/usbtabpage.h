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

#ifndef USBTABPAGE_H
#define USBTABPAGE_H

#include "basetabpage.h"

class PUSB;

namespace Ui
{
    class UsbTabPage;
}

/**
 * @brief The USB devices of a server, and which of them may be passed through to VMs
 *
 * C# Equivalent: XenAdmin.TabPages.UsbPage. A device is given to a VM on the USB page of the VM's properties.
 */
class UsbTabPage : public BaseTabPage
{
    Q_OBJECT

    public:
        explicit UsbTabPage(QWidget* parent = nullptr);
        ~UsbTabPage() override;

        QString GetTitle() const override { return tr("USB"); }
        Type GetType() const override { return Type::Usb; }
        QString HelpID() const override { return QStringLiteral("TabPageUSB"); }
        bool IsApplicableForObjectType(XenObjectType objectType) const override;

    protected:
        void refreshContent() override;
        void removeObject() override;
        void updateObject() override;

    private:
        void onCacheItemChanged(XenConnection* connection, XenObjectType type, const QString& ref);
        void updateButton();
        void togglePassthrough();
        QSharedPointer<PUSB> selectedDevice() const;

        Ui::UsbTabPage* ui;
        bool m_refreshPending = false;
};

#endif // USBTABPAGE_H
