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

#include "hostntolprompt.h"
#include "../../mainwindow.h"
#include "xenlib/xen/host.h"
#include "xenlib/xen/pool.h"
#include <QApplication>
#include <QMessageBox>
#include <QThread>

namespace
{
    bool ask(const QString& text)
    {
        bool yes = false;
        const auto show = [&yes, &text]()
        {
            yes = QMessageBox::question(MainWindow::instance(), HostAbstractAction::tr("High Availability"), text,
                                        QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
        };
        if (QThread::currentThread() == qApp->thread())
            show();
        else
            QMetaObject::invokeMethod(qApp, show, Qt::BlockingQueuedConnection);
        return yes;
    }

    QString text(HostNtolPrompt::Operation operation, bool toZero)
    {
        switch (operation)
        {
            case HostNtolPrompt::Operation::EnterMaintenanceMode:
                return toZero ? HostAbstractAction::tr("Pool '%1' has HA enabled. If you put server '%2' into maintenance mode, HA would no longer be guaranteed for this pool.\n\n"
                                                       "Are you sure you want to continue?")
                              : HostAbstractAction::tr("Pool '%1' has HA enabled, and failover tolerance is currently %3. You cannot put server '%2' into maintenance mode "
                                                       "and keep this configuration.\n\nDo you want to reduce the failover tolerance to %4 and continue?");
            case HostNtolPrompt::Operation::Reboot:
                return toZero ? HostAbstractAction::tr("Pool '%1' has HA enabled. If you reboot server '%2', HA will no longer be guaranteed.\n\n"
                                                       "Are you sure you want to continue?")
                              : HostAbstractAction::tr("Pool '%1' has HA enabled, and failover tolerance is currently %3. You cannot reboot server '%2' "
                                                       "and keep this configuration.\n\nDo you want to reduce the failover tolerance to %4 and continue?");
            case HostNtolPrompt::Operation::ShutDown:
                break;
        }
        return toZero ? HostAbstractAction::tr("Pool '%1' has HA enabled. If you shut down server '%2', HA will no longer be guaranteed.\n\n"
                                               "Are you sure you want to continue?")
                      : HostAbstractAction::tr("Pool '%1' has HA enabled, and failover tolerance is currently %3. You cannot shut down server '%2' "
                                               "and keep this configuration.\n\nDo you want to reduce the failover tolerance to %4 and continue?");
    }
}

HostAbstractAction::AcceptNtolChanges HostNtolPrompt::ForOperation(Operation operation, const QSharedPointer<Host>& host)
{
    const QString hostName = host ? host->GetName() : QString();
    return [operation, hostName](QSharedPointer<Pool> pool, qint64 current, qint64 target)
    {
        QString question = text(operation, target == 0);
        question = target == 0 ? question.arg(pool->GetName(), hostName)
                               : question.arg(pool->GetName(), hostName, QString::number(current), QString::number(target));
        return !ask(question);
    };
}

HostAbstractAction::AcceptNtolChangesOnEnable HostNtolPrompt::ForEnable()
{
    return [](QSharedPointer<Pool> pool, QSharedPointer<Host> host, qint64 current, qint64 max)
    {
        return ask(HostAbstractAction::tr("Pool '%1' has HA enabled. You have just taken server '%2' out of maintenance mode, and may now increase "
                                          "the pool's failover tolerance from %3 to %4.\n\nWould you like to do this?")
                       .arg(pool->GetName(), host->GetName(), QString::number(current), QString::number(max)));
    };
}
