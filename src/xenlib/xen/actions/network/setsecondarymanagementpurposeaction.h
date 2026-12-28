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

#ifndef SETSECONDARYMANAGEMENTPURPOSEACTION_H
#define SETSECONDARYMANAGEMENTPURPOSEACTION_H

#include "../../asyncoperation.h"
#include <QSharedPointer>
#include <QList>
#include <QPair>

class Pool;
class PIF;

/**
 * @brief SetSecondaryManagementPurposeAction - updates management_purpose other_config
 *
 * Qt port of C# XenAdmin.Actions.SetSecondaryManagementPurposeAction.
 * C# path: XenModel/Actions/Network/SetSecondaryManagementPurposeAction.cs
 */
class SetSecondaryManagementPurposeAction : public AsyncOperation
{
    Q_OBJECT

    public:
        //! @param purposes The new purpose of each PIF. In a pool, the other servers' PIFs on the same network get it too.
        SetSecondaryManagementPurposeAction(XenConnection* connection,
                                            const QSharedPointer<Pool>& pool,
                                            const QList<QPair<QSharedPointer<PIF>, QString>>& purposes,
                                            QObject* parent = nullptr);

    protected:
        void run() override;

    private:
        QSharedPointer<Pool> m_pool;
        QList<QPair<QSharedPointer<PIF>, QString>> m_purposes;
};

#endif // SETSECONDARYMANAGEMENTPURPOSEACTION_H
