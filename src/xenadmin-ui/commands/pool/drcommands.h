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

// C# equivalents: DRConfigureCommand.cs, DisasterRecoveryCommand.cs

#ifndef DRCOMMANDS_H
#define DRCOMMANDS_H

#include "poolcommand.h"

//! Disaster recovery works for the pool or the standalone server of whatever is selected
class DRCommand : public PoolCommand
{
    Q_OBJECT

    public:
        explicit DRCommand(MainWindow* mainWindow, QObject* parent = nullptr);

        bool CanRun() const override;

    protected:
        //! None if objects of several pools are selected, or if there is no connection
        QSharedPointer<Pool> getTargetPool() const;
};

//! Selects the SRs on which the pool keeps a copy of its VM configuration
class DRConfigureCommand : public DRCommand
{
    Q_OBJECT

    public:
        explicit DRConfigureCommand(MainWindow* mainWindow, QObject* parent = nullptr);

        void Run() override;
        QString MenuText() const override;
};

//! Recovers the VMs of another pool from its mirrored storage
class DisasterRecoveryCommand : public DRCommand
{
    Q_OBJECT

    public:
        explicit DisasterRecoveryCommand(MainWindow* mainWindow, QObject* parent = nullptr);

        void Run() override;
        QString MenuText() const override;
};

#endif // DRCOMMANDS_H
