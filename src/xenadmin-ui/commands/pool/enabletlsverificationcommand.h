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

#ifndef ENABLETLSVERIFICATIONCOMMAND_H
#define ENABLETLSVERIFICATIONCOMMAND_H

#include "../command.h"

class Pool;

/**
 * @brief Makes the servers of a pool verify each other's TLS certificates
 *
 * C# Equivalent: XenAdmin.Commands.EnableTlsVerificationCommand
 */
class EnableTlsVerificationCommand : public Command
{
    Q_OBJECT

    public:
        explicit EnableTlsVerificationCommand(MainWindow* mainWindow, QObject* parent = nullptr);

        bool CanRun() const override;
        void Run() override;
        QString MenuText() const override;
        //! Why it can't run at the moment; empty if it can or if it doesn't apply at all
        QString GetCantRunReason() const;

        //! The servers can do it, but it is not turned on
        static bool IsApplicable(XenConnection* connection);
        //! Offers it after connecting (C# MainWindow.CheckTlsVerification), but only once per pool until the program
        //! exits, and not to users who may not do it
        static void OfferAfterConnecting(MainWindow* mainWindow, XenConnection* connection);

    private:
        static QString cantRunReason(XenConnection* connection);
        static void enable(XenConnection* connection);
        XenConnection* selectedConnection() const;
};

#endif // ENABLETLSVERIFICATIONCOMMAND_H
