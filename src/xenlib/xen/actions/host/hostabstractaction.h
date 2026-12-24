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

#ifndef HOSTABSTRACTACTION_H
#define HOSTABSTRACTACTION_H

#include "../../asyncoperation.h"
#include "../../host.h"
#include <functional>

class Pool;

/**
 * @brief What the actions that take a server out of the pool for a while, or bring it back, have in common
 *
 * C# Equivalent: XenAdmin.Actions.HostActions.HostAbstractAction
 */
class XENLIB_EXPORT HostAbstractAction : public AsyncOperation
{
    Q_OBJECT

    public:
        //! Asks if the number of server failures that HA tolerates may be lowered from current to target.
        //! Called on the thread that runs the action. Returns true to cancel (as in C#).
        using AcceptNtolChanges = std::function<bool(QSharedPointer<Pool> pool, qint64 current, qint64 target)>;
        //! Asks if that number may be raised again. Returns true to do so.
        using AcceptNtolChangesOnEnable = std::function<bool(QSharedPointer<Pool> pool, QSharedPointer<Host> host, qint64 current, qint64 max)>;

    protected:
        HostAbstractAction(QSharedPointer<Host> host, const QString& title, const QString& description,
                           const AcceptNtolChanges& acceptNtolChanges, const AcceptNtolChangesOnEnable& acceptNtolChangesOnEnable,
                           QObject* parent);

        //! Makes sure that HA allows one server less. Leaves run() if the user doesn't agree.
        void maybeReduceNtolBeforeOp();
        //! Disables the server and shuts down its VMs. If that fails, the server is enabled again.
        void shutdownVMs(bool isForReboot);
        //! Ends maintenance mode; then the user may be asked to raise the number of failures to tolerate
        void enableHost(int start, int finish, bool queryNtolIncrease);
        //! After an error; does not throw
        void tryEnableHost();

        QSharedPointer<Host> m_host;

    private:
        AcceptNtolChanges m_acceptNtolChanges;
        AcceptNtolChangesOnEnable m_acceptNtolChangesOnEnable;
};

#endif // HOSTABSTRACTACTION_H
