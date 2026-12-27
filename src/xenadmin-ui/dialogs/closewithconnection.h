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

#ifndef CLOSEWITHCONNECTION_H
#define CLOSEWITHCONNECTION_H

#include "xenlib/xen/network/connection.h"
#include <QApplication>
#include <QTimer>
#include <QWidget>

/**
 * For windows that are not modal: closes them when their server is disconnected, lost or removed,
 * because everything they show is gone then.
 *
 * C# MainWindow.CloseActiveWizards and XenDialogBase.CloseAll
 */
namespace CloseWithConnection
{
    inline void Close(QWidget* window)
    {
        // A question of this window may be open. The code that asked it still needs the window, so
        // close the question first, and the window once that code has returned.
        for (QWidget* parent = QApplication::activeModalWidget(); parent; parent = parent->parentWidget())
        {
            if (parent == window)
            {
                if (QApplication::activeModalWidget() == window)
                    break;
                QApplication::activeModalWidget()->close();
                QTimer::singleShot(100, window, [window]() { Close(window); });
                return;
            }
        }
        window->close();
    }

    inline void Register(QWidget* window, XenConnection* connection)
    {
        if (connection)
            QObject::connect(connection, &XenConnection::BeforeConnectionEnd, window, [window]() { Close(window); });
    }
}

#endif // CLOSEWITHCONNECTION_H
