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

#ifndef BALLOONINGWIZARD_H
#define BALLOONINGWIZARD_H

#include <QWizard>
#include <QSharedPointer>
#include <QList>
#include "xen/vm.h"

namespace Ui { class BallooningWizard; }
class BallooningDialog;

class BallooningWizard : public QWizard
{
    Q_OBJECT
    public:
        explicit BallooningWizard(const QList<QSharedPointer<VM>>& vms, QWidget* parent = nullptr);
        ~BallooningWizard() override;
        void accept() override;
    protected:
        void initializePage(int id) override;
        bool validateCurrentPage() override;
        bool eventFilter(QObject* watched, QEvent* event) override;
    private:
        QList<QSharedPointer<VM>> selectedVMs() const;
        Ui::BallooningWizard* ui;
        QList<QSharedPointer<VM>> m_vms;
        BallooningDialog* m_editor = nullptr;
};

#endif
