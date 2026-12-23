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

#include "xenapi_Object.h"
#include "../api.h"
#include "../jsonrpcclient.h"
#include "../session.h"
#include <stdexcept>

namespace XenAPI
{
    namespace
    {
        void call(Session* session, const QString& method, const QString& ref, const QStringList& arguments)
        {
            if (!session || !session->IsLoggedIn())
                throw std::runtime_error("Not connected to XenServer");

            QVariantList params;
            params << session->GetSessionID() << ref;
            for (const QString& argument : arguments)
                params << argument;

            XenRpcAPI api(session);
            const QByteArray response = session->SendApiRequest(api.BuildJsonRpcCall(method, params));
            if (response.isEmpty())
                throw std::runtime_error("Empty response from server");
            api.ParseJsonRpcResponse(response);
            const QString error = Xen::JsonRpcClient::lastError();
            if (!error.isEmpty())
                throw std::runtime_error(error.toStdString());
        }
    }

    void Object::add_tags(Session* session, const QString& type, const QString& ref, const QString& tag)
    {
        call(session, type + ".add_tags", ref, {tag});
    }

    void Object::remove_tags(Session* session, const QString& type, const QString& ref, const QString& tag)
    {
        call(session, type + ".remove_tags", ref, {tag});
    }

    void Object::remove_from_other_config(Session* session, const QString& type, const QString& ref, const QString& key)
    {
        call(session, type + ".remove_from_other_config", ref, {key});
    }

    void Object::set_in_other_config(Session* session, const QString& type, const QString& ref, const QString& key, const QString& value)
    {
        remove_from_other_config(session, type, ref, key);
        call(session, type + ".add_to_other_config", ref, {key, value});
    }
}
