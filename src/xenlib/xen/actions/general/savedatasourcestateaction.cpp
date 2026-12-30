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

#include "savedatasourcestateaction.h"
#include "getdatasourcesaction.h"
#include "../../network/connection.h"
#include "../../../xencache.h"
#include "../../pool.h"
#include "../../xenapi/xenapi_Host.h"
#include "../../xenapi/xenapi_VM.h"
#include "../../xenapi/xenapi_Pool.h"

SaveDataSourceStateAction::SaveDataSourceStateAction(XenConnection* connection,
                                                     XenObjectType objectType,
                                                     const QString& objectRef,
                                                     const QString& objectUuid,
                                                     const QSet<QString>& previousDataSources,
                                                     const QSet<QString>& dataSources,
                                                     const QVariantMap& graphs,
                                                     QObject* parent)
    : AsyncOperation(connection, "Save data source state", "Saving performance graph settings...", true, parent),
      m_objectType(objectType),
      m_objectRef(objectRef),
      m_objectUuid(objectUuid),
      m_previousDataSources(previousDataSources),
      m_dataSources(dataSources),
      m_graphs(graphs)
{
    if (this->m_objectType == XenObjectType::Host)
    {
        this->AddApiMethodToRoleCheck("host.record_data_source");
        this->AddApiMethodToRoleCheck("host.forget_data_source_archives");
    } else if (this->m_objectType == XenObjectType::VM)
    {
        this->AddApiMethodToRoleCheck("VM.record_data_source");
        this->AddApiMethodToRoleCheck("VM.forget_data_source_archives");
    }
    this->AddApiMethodToRoleCheck("pool.set_gui_config");
}

void SaveDataSourceStateAction::run()
{
    // Nothing to turn on or off on the server when graphs were only moved
    if (this->m_dataSources != this->m_previousDataSources)
        this->updateDataSources();

    XenConnection* connection = this->GetConnection();
    XenCache* cache = connection ? connection->GetCache() : nullptr;
    QSharedPointer<Pool> pool = cache ? cache->GetPoolOfOne() : QSharedPointer<Pool>();
    if (!pool)
        return;

    QVariantMap guiConfig = pool->GUIConfig();
    for (auto it = guiConfig.begin(); it != guiConfig.end();)
    {
        const QString& key = it.key();
        if ((key.startsWith("XenCenter.GraphLayout.") || key.startsWith("XenCenter.GraphName.")) && key.contains(this->m_objectUuid))
            it = guiConfig.erase(it);
        else
            ++it;
    }
    for (auto it = this->m_graphs.constBegin(); it != this->m_graphs.constEnd(); ++it)
        guiConfig.insert(it.key(), it.value());

    XenAPI::Pool::set_gui_config(this->GetSession(), pool->OpaqueRef(), guiConfig);
}

void SaveDataSourceStateAction::updateDataSources()
{
    GetDataSourcesAction get(this->GetConnection(), this->m_objectType, this->m_objectRef);
    get.RunSync(this->GetSession());
    if (get.HasError())
        throw std::runtime_error(get.GetErrorMessage().toStdString());

    for (const QVariantMap& source : get.DataSources())
    {
        const QString name = source.value("name_label").toString();
        const bool wanted = this->m_dataSources.contains(name);
        // Turning one off deletes what the server has recorded. Others may use those that were in no graph.
        if (source.value("standard").toBool() || (!wanted && !this->m_previousDataSources.contains(name))
            || source.value("enabled", true).toBool() == wanted)
            continue;

        if (this->m_objectType == XenObjectType::Host)
        {
            if (wanted)
                XenAPI::Host::record_data_source(this->GetSession(), this->m_objectRef, name);
            else
                XenAPI::Host::forget_data_source_archives(this->GetSession(), this->m_objectRef, name);
        } else if (this->m_objectType == XenObjectType::VM)
        {
            if (wanted)
                XenAPI::VM::record_data_source(this->GetSession(), this->m_objectRef, name);
            else
                XenAPI::VM::forget_data_source_archives(this->GetSession(), this->m_objectRef, name);
        }
    }
}
