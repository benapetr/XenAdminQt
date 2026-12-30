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

#ifndef NICSTABPAGE_H
#define NICSTABPAGE_H

#include "basetabpage.h"
#include <QPoint>
#include <QSharedPointer>

QT_BEGIN_NAMESPACE
namespace Ui
{
    class NICsTabPage;
}
QT_END_NAMESPACE

class PIF;

/**
 * NICs tab page showing physical network interfaces (PIFs).
 * Matches C# XenAdmin NICPage.cs.
 *
 * Shows: NIC name, MAC, Link Status, Speed, Duplex, Vendor, Device, Bus Path, FCoE, SR-IOV
 *
 * Applicable to Hosts only.
 */
class NICsTabPage : public BaseTabPage
{
    Q_OBJECT

    public:
        explicit NICsTabPage(QWidget* parent = nullptr);
        ~NICsTabPage();

        QString GetTitle() const override
        {
            return "NICs";
        }
        Type GetType() const override
        {
            return Type::Nics;
        }
        QString HelpID() const override
        {
            return "TabPageNICs";
        }
        bool IsApplicableForObjectType(XenObjectType objectType) const override;

    protected:
        void refreshContent() override;
        bool isRelated(XenObjectType type, const QString& ref) const override;

    private:
        Ui::NICsTabPage* ui;

        void populateNICs();
        void addNICRow(const QSharedPointer<PIF>& pif);
        void updateButtonStates();

    private slots:
        void onSelectionChanged();
        void onCreateBondClicked();
        void onDeleteBondClicked();
        void onRescanClicked();
        void showNICsContextMenu(const QPoint& pos);
};

#endif // NICSTABPAGE_H
