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

#ifndef HOSTMAINTENANCEMODECOMMAND_H
#define HOSTMAINTENANCEMODECOMMAND_H

#include "hostcommand.h"
#include <QSharedPointer>

class Host;

/**
 * @brief Command to enter/exit host maintenance mode
 *
 * Similar to the original C# HostMaintenanceModeCommand, this handles
 * putting hosts into and out of maintenance mode.
 */
class HostMaintenanceModeCommand : public HostCommand
{
    Q_OBJECT

    public:
        /**
         * @brief Dynamic enter/exit constructor
         */
        explicit HostMaintenanceModeCommand(MainWindow* mainWindow, QObject* parent = nullptr);

        /**
         * @brief Explicit enter/exit constructor
         */
        HostMaintenanceModeCommand(MainWindow* mainWindow, bool enterMode, QObject* parent = nullptr);

        /**
         * @brief Constructor with selection
         */
        HostMaintenanceModeCommand(MainWindow* mainWindow, const QStringList& selection, bool enterMode = true, QObject* parent = nullptr);

        /**
         * @brief Constructor with explicit host target
         */
        HostMaintenanceModeCommand(MainWindow* mainWindow, QSharedPointer<Host> host, bool enterMode = true, QObject* parent = nullptr);

        // Command interface
        bool CanRun() const override;
        void Run() override;
        QString MenuText() const override;

    private:
        void enterMaintenanceMode(const QSharedPointer<Host>& host);
        void exitMaintenanceMode(const QSharedPointer<Host>& host);

        bool m_enterMode; // true = enter maintenance mode, false = exit maintenance mode
        bool m_enterModeSpecified;
};

#endif // HOSTMAINTENANCEMODECOMMAND_H
