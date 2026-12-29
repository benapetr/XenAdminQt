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

#include "vmsnapshotdeleteaction.h"
#include "../../../xen/network/connection.h"
#include "../../xenapi/xenapi_VM.h"
#include "vmdestroyaction.h"
#include "../../vm.h"
#include <QtCore/QDebug>

VMSnapshotDeleteAction::VMSnapshotDeleteAction(QSharedPointer<VM> snapshot,
                                               QObject* parent)
    : AsyncOperation(snapshot ? snapshot->GetConnection() : nullptr,
                     "Delete snapshot",
                     "Deleting snapshot...",
                     parent),
      m_snapshot(snapshot)
{
    if (!m_snapshot || !m_snapshot->IsValid())
    {
        qWarning() << "VMSnapshotDeleteAction: Invalid snapshot VM object";
        return;
    }

    // Update title with actual name
    SetTitle(QString("Delete snapshot '%1'").arg(m_snapshot->GetName()));

    // RBAC dependencies (matches C# VMSnapshotDeleteAction)
    this->AddApiMethodToRoleCheck("VM.destroy");
    this->AddApiMethodToRoleCheck("VDI.destroy");
    if (this->m_snapshot->GetPowerState() == "Suspended")
        this->AddApiMethodToRoleCheck("VM.hard_shutdown");
}

void VMSnapshotDeleteAction::run()
{
    if (!m_snapshot || !m_snapshot->IsValid())
    {
        setError("Invalid snapshot VM object");
        return;
    }

    try
    {
        SetDescription(QString("Deleting snapshot '%1'...").arg(m_snapshot->GetName()));
        SetPercentComplete(0);

        // Check if snapshot is suspended - if so, hard shutdown first
        if (m_snapshot->GetPowerState() == "Suspended")
        {
            SetDescription("Shutting down suspended snapshot...");
            XenAPI::VM::hard_shutdown(GetSession(), m_snapshot->OpaqueRef());
            qDebug() << "Snapshot hard shutdown completed";
        }

        SetPercentComplete(20);

        this->checkCancelled(); // Without its disks the snapshot is of no use

        // The snapshot, then the disks it owns; fails if one of them could not be deleted
        VMDestroyAction::DestroyVM(GetSession(), m_snapshot->OpaqueRef(), true);

        SetPercentComplete(100);
        SetDescription(QString("Snapshot '%1' deleted").arg(m_snapshot->GetName()));

    } catch (const std::exception& e)
    {
        setError(QString::fromUtf8(e.what()));
    }
}
