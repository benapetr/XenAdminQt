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

#include "setusbpassthroughaction.h"
#include "../../host.h"
#include "../../pusb.h"
#include "../../xenapi/xenapi_PUSB.h"

// C# shows PUSB.Name(), which is always empty; name the device by its description instead
SetUsbPassthroughAction::SetUsbPassthroughAction(QSharedPointer<PUSB> pusb, bool passthroughEnabled, QObject* parent)
    : AsyncOperation(pusb->GetConnection(),
                     (passthroughEnabled ? tr("Enabling USB pass-through for %1") : tr("Disabling USB pass-through for %1")).arg(pusb->Description()),
                     QString(), parent),
      m_pusbRef(pusb->OpaqueRef()),
      m_passthroughEnabled(passthroughEnabled)
{
    if (const QSharedPointer<Host> host = pusb->GetHost())
        this->setAppliesToFromObject(host);
    this->AddApiMethodToRoleCheck("PUSB.set_passthrough_enabled");
}

void SetUsbPassthroughAction::run()
{
    XenAPI::PUSB::set_passthrough_enabled(this->GetSession(), this->m_pusbRef, this->m_passthroughEnabled);
    this->SetDescription(this->m_passthroughEnabled ? tr("USB pass-through enabled") : tr("USB pass-through disabled"));
}
