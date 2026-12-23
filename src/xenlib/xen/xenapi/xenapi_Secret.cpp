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

#include "xenapi_Secret.h"
#include "../api.h"
#include "../session.h"
#include <stdexcept>
#include <QVariantMap>

namespace XenAPI
{
    QString Secret::create(Session* session, const QString& value)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        // Create a secret record with the value
        QVariantMap record;
        record["value"] = value;

        QVariantList params;
        params << session->GetSessionID() << record;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("secret.create", params);
        QByteArray response = session->SendApiRequest(request);

        // Returns secret reference, then get UUID from it
        QString secretRef = api.ParseJsonRpcResponse(response).toString();

        // Get the UUID
        QVariantList getUuidParams;
        getUuidParams << session->GetSessionID() << secretRef;
        QByteArray uuidRequest = api.BuildJsonRpcCall("secret.get_uuid", getUuidParams);
        QByteArray uuidResponse = session->SendApiRequest(uuidRequest);
        return api.ParseJsonRpcResponse(uuidResponse).toString();
    }

    QString Secret::get_by_uuid(Session* session, const QString& uuid)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << uuid;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("secret.get_by_uuid", params);
        QByteArray response = session->SendApiRequest(request);
        return api.ParseJsonRpcResponse(response).toString();
    }

    QString Secret::get_value(Session* session, const QString& secret)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << secret;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("secret.get_value", params);
        QByteArray response = session->SendApiRequest(request);
        return api.ParseJsonRpcResponse(response).toString();
    }

    void Secret::destroy(Session* session, const QString& secret)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << secret;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("secret.destroy", params);
        QByteArray response = session->SendApiRequest(request);
        api.ParseJsonRpcResponse(response); // Check for errors
    }

} // namespace XenAPI
