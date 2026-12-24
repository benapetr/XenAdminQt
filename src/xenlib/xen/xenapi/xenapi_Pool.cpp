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

#include "xenapi_Pool.h"
#include "../api.h"
#include "../jsonrpcclient.h"
#include "../session.h"
#include <stdexcept>

namespace XenAPI
{
    QVariant Pool::get_all(Session* session)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID();

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.get_all", params);
        QByteArray response = session->SendApiRequest(request);
        return api.ParseJsonRpcResponse(response);
    }

    QVariantMap Pool::get_all_records(Session* session)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID();

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.get_all_records", params);
        QByteArray response = session->SendApiRequest(request);

        QVariant result = api.ParseJsonRpcResponse(response);
        if (result.canConvert<QVariantMap>())
        {
            return result.toMap();
        }

        return QVariantMap();
    }

    void Pool::set_default_SR(Session* session, const QString& pool, const QString& sr)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << pool << sr;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.set_default_SR", params);
        QByteArray response = session->SendApiRequest(request);
        api.ParseJsonRpcResponse(response); // Check for errors
    }

    void Pool::set_suspend_image_SR(Session* session, const QString& pool, const QString& sr)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << pool << sr;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.set_suspend_image_SR", params);
        QByteArray response = session->SendApiRequest(request);
        api.ParseJsonRpcResponse(response); // Check for errors
    }

    void Pool::set_crash_dump_SR(Session* session, const QString& pool, const QString& sr)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << pool << sr;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.set_crash_dump_SR", params);
        QByteArray response = session->SendApiRequest(request);
        api.ParseJsonRpcResponse(response); // Check for errors
    }

    void Pool::enable_external_auth(Session* session, const QString& pool, const QVariantMap& config,
                                    const QString& serviceName, const QString& authType)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << pool << config << serviceName << authType;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.enable_external_auth", params);
        QByteArray response = session->SendApiRequest(request);
        api.ParseJsonRpcResponse(response);
    }

    void Pool::disable_external_auth(Session* session, const QString& pool, const QVariantMap& config)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << pool << config;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.disable_external_auth", params);
        QByteArray response = session->SendApiRequest(request);
        api.ParseJsonRpcResponse(response);
    }

    QString Pool::async_designate_new_master(Session* session, const QString& host)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << host;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("Async.pool.designate_new_master", params);
        QByteArray response = session->SendApiRequest(request);
        return api.ParseJsonRpcResponse(response).toString(); // Returns task ref
    }

    QString Pool::async_management_reconfigure(Session* session, const QString& network)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << network;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("Async.pool.management_reconfigure", params);
        QByteArray response = session->SendApiRequest(request);
        return api.ParseJsonRpcResponse(response).toString(); // Returns task ref
    }

    QVariantMap Pool::get_record(Session* session, const QString& pool)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << pool;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.get_record", params);
        QByteArray response = session->SendApiRequest(request);
        return api.ParseJsonRpcResponse(response).toMap();
    }

    QString Pool::get_master(Session* session, const QString& pool)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << pool;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.get_master", params);
        QByteArray response = session->SendApiRequest(request);
        return api.ParseJsonRpcResponse(response).toString();
    }

    QString Pool::async_join(Session* session, const QString& master_address,
                             const QString& master_username, const QString& master_password)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << master_address << master_username << master_password;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("Async.pool.join", params);
        QByteArray response = session->SendApiRequest(request);
        return api.ParseJsonRpcResponse(response).toString();
    }

    void Pool::eject(Session* session, const QString& host)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << host;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.eject", params);
        session->SendApiRequest(request);
    }

    void Pool::set_name_label(Session* session, const QString& pool, const QString& label)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << pool << label;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.set_name_label", params);
        session->SendApiRequest(request);
    }

    void Pool::set_name_description(Session* session, const QString& pool, const QString& description)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << pool << description;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.set_name_description", params);
        session->SendApiRequest(request);
    }

    void Pool::set_tags(Session* session, const QString& pool, const QStringList& tags)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << pool << tags;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.set_tags", params);
        session->SendApiRequest(request);
    }

    void Pool::set_gui_config(Session* session, const QString& pool, const QVariantMap& guiConfig)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << pool << guiConfig;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.set_gui_config", params);
        QByteArray response = session->SendApiRequest(request);
        api.ParseJsonRpcResponse(response);
    }

    void Pool::set_other_config(Session* session, const QString& pool, const QVariantMap& otherConfig)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << pool << otherConfig;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.set_other_config", params);
        QByteArray response = session->SendApiRequest(request);
        api.ParseJsonRpcResponse(response);
    }

    void Pool::add_to_gui_config(Session* session, const QString& pool, const QString& key, const QString& value)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << pool << key << value;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.add_to_gui_config", params);
        QByteArray response = session->SendApiRequest(request);
        api.ParseJsonRpcResponse(response);
    }

    void Pool::remove_from_gui_config(Session* session, const QString& pool, const QString& key)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << pool << key;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.remove_from_gui_config", params);
        QByteArray response = session->SendApiRequest(request);
        api.ParseJsonRpcResponse(response);
    }

    void Pool::add_to_other_config(Session* session, const QString& pool, const QString& key, const QString& value)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << pool << key << value;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.add_to_other_config", params);
        QByteArray response = session->SendApiRequest(request);
        api.ParseJsonRpcResponse(response);
    }

    void Pool::remove_from_other_config(Session* session, const QString& pool, const QString& key)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << pool << key;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.remove_from_other_config", params);
        QByteArray response = session->SendApiRequest(request);
        api.ParseJsonRpcResponse(response);
    }

    void Pool::set_migration_compression(Session* session, const QString& pool, bool enabled)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << pool << enabled;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.set_migration_compression", params);
        QByteArray response = session->SendApiRequest(request);
        if (response.isEmpty())
            throw std::runtime_error("Empty response from server");
        api.ParseJsonRpcResponse(response); // Check for errors
        const QString error = Xen::JsonRpcClient::lastError();
        if (!error.isEmpty())
            throw std::runtime_error(error.toStdString());
    }

    void Pool::set_live_patching_disabled(Session* session, const QString& pool, bool value)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << pool << value;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.set_live_patching_disabled", params);
        QByteArray response = session->SendApiRequest(request);
        api.ParseJsonRpcResponse(response); // Check for errors
    }

    void Pool::set_igmp_snooping_enabled(Session* session, const QString& pool, bool value)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << pool << value;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.set_igmp_snooping_enabled", params);
        QByteArray response = session->SendApiRequest(request);
        api.ParseJsonRpcResponse(response); // Check for errors
    }

    void Pool::enable_ssl_legacy(Session* session, const QString& pool)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << pool;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.enable_ssl_legacy", params);
        QByteArray response = session->SendApiRequest(request);
        api.ParseJsonRpcResponse(response); // Check for errors
    }

    void Pool::disable_ssl_legacy(Session* session, const QString& pool)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << pool;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.disable_ssl_legacy", params);
        QByteArray response = session->SendApiRequest(request);
        api.ParseJsonRpcResponse(response); // Check for errors
    }

    void Pool::set_ssl_legacy(Session* session, const QString& pool, bool enable)
    {
        if (enable)
        {
            Pool::enable_ssl_legacy(session, pool);
        } else
        {
            Pool::disable_ssl_legacy(session, pool);
        }
    }

    QString Pool::async_enable_ha(Session* session, const QStringList& heartbeat_srs,
                                  const QVariantMap& configuration)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << QVariant(heartbeat_srs) << configuration;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("Async.pool.enable_ha", params);
        QByteArray response = session->SendApiRequest(request);
        return api.ParseJsonRpcResponse(response).toString();
    }

    QString Pool::async_disable_ha(Session* session)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID();

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("Async.pool.disable_ha", params);
        QByteArray response = session->SendApiRequest(request);
        return api.ParseJsonRpcResponse(response).toString();
    }

    void Pool::set_ha_host_failures_to_tolerate(Session* session, const QString& pool, qint64 value)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << pool << value;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.set_ha_host_failures_to_tolerate", params);
        session->SendApiRequest(request);
    }

    qint64 Pool::ha_compute_max_host_failures_to_tolerate(Session* session)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID();

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.ha_compute_max_host_failures_to_tolerate", params);
        QByteArray response = session->SendApiRequest(request);
        return api.ParseJsonRpcResponse(response).toLongLong();
    }

    qint64 Pool::ha_compute_hypothetical_max_host_failures_to_tolerate(Session* session,
                                                                       const QVariantMap& configuration)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << configuration;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.ha_compute_hypothetical_max_host_failures_to_tolerate", params);
        QByteArray response = session->SendApiRequest(request);
        return api.ParseJsonRpcResponse(response).toLongLong();
    }

    void Pool::send_wlb_configuration(Session* session, const QVariantMap& config)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << config;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.send_wlb_configuration", params);
        QByteArray response = session->SendApiRequest(request);
        api.ParseJsonRpcResponse(response);
    }

    void Pool::emergency_transition_to_master(Session* session)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID();

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.emergency_transition_to_master", params);
        session->SendApiRequest(request);
    }

    QString Pool::async_sync_database(Session* session)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID();

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("Async.pool.sync_database", params);
        QByteArray response = session->SendApiRequest(request);
        return api.ParseJsonRpcResponse(response).toString();
    }

    void Pool::rotate_secret(Session* session, const QString& pool)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << pool;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.rotate_secret", params);
        QByteArray response = session->SendApiRequest(request);
        api.ParseJsonRpcResponse(response); // Parse to check for errors
    }

    void Pool::enable_tls_verification(Session* session)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        XenRpcAPI api(session);
        const QByteArray request = api.BuildJsonRpcCall("pool.enable_tls_verification", {session->GetSessionID()});
        api.ParseJsonRpcResponse(session->SendApiRequest(request)); // Parse to check for errors
    }

    QVariantList Pool::create_VLAN_from_PIF(Session* session, const QString& pif,
                                             const QString& network, qint64 vlan)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << pif << network << vlan;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("pool.create_VLAN_from_PIF", params);
        QByteArray response = session->SendApiRequest(request);
        return api.ParseJsonRpcResponse(response).toList();
    }

    QString Pool::async_create_VLAN_from_PIF(Session* session, const QString& pif,
                                              const QString& network, qint64 vlan)
    {
        if (!session || !session->IsLoggedIn())
            throw std::runtime_error("Not connected to XenServer");

        QVariantList params;
        params << session->GetSessionID() << pif << network << vlan;

        XenRpcAPI api(session);
        QByteArray request = api.BuildJsonRpcCall("Async.pool.create_VLAN_from_PIF", params);
        QByteArray response = session->SendApiRequest(request);
        return api.ParseJsonRpcResponse(response).toString();
    }

} // namespace XenAPI
