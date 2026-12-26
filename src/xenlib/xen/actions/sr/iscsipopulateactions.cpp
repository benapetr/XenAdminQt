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

#include "iscsipopulateactions.h"
#include "../../failure.h"
#include "../../network/connection.h"
#include "../../pool.h"
#include "../../xenapi/xenapi_SR.h"
#include "../../../utils/misc.h"
#include "../../../xencache.h"
#include <QHostAddress>
#include <QXmlStreamReader>
#include <algorithm>
#include <stdexcept>

namespace
{
    //! The children of the element that the reader is at, by their names in lower case
    QHash<QString, QString> readFields(QXmlStreamReader& reader)
    {
        QHash<QString, QString> fields;
        while (reader.readNextStartElement())
        {
            const QString name = reader.name().toString().toLower();
            fields.insert(name, reader.readElementText(QXmlStreamReader::SkipChildElements).trimmed());
        }
        return fields;
    }

    //! The entries of each element with that name. Returns false if the XML is broken
    bool readLists(const QString& xml, const QString& listName, QList<QHash<QString, QString>>& entries)
    {
        QXmlStreamReader reader(xml.trimmed());
        while (!reader.atEnd())
        {
            if (reader.readNext() != QXmlStreamReader::StartElement || reader.name().toString() != listName)
                continue;
            while (reader.readNextStartElement())
                entries.append(readFields(reader));
        }
        return !reader.hasError();
    }

    //! C# ISCSIPopulateIQNsAction.ParseIPAddress
    QString withBracketsIfIPv6(const QString& address)
    {
        const QHostAddress ip(address);
        return ip.protocol() == QAbstractSocket::IPv6Protocol ? QString("[%1]").arg(address) : address;
    }

    template <typename T> T toNumber(const QString& text, T fallback)
    {
        bool ok = false;
        const qint64 number = text.toLongLong(&ok);
        return ok ? static_cast<T>(number) : fallback;
    }
}

bool IscsiTarget::Parse(const QString& text, QString& host, quint16& port)
{
    host = text.trimmed();
    port = DEFAULT_PORT;

    QString portText;
    const int bracket = host.startsWith('[') ? host.indexOf(']') : -1;
    if (bracket > 0)
    {
        const QString rest = host.mid(bracket + 1);
        host.truncate(bracket + 1);
        if (rest.isEmpty())
            return host.size() > 2;
        if (!rest.startsWith(':'))
            return false;
        portText = rest.mid(1);
    } else if (host.count(':') == 1)
    {
        portText = host.section(':', 1);
        host = host.section(':', 0, 0).trimmed();
    } else
    {
        host = withBracketsIfIPv6(host);
        return !host.isEmpty();
    }

    bool ok = false;
    port = portText.trimmed().toUShort(&ok);
    return ok && port > 0 && !host.isEmpty();
}

IscsiPopulateAction::IscsiPopulateAction(XenConnection* connection, const QString& title, const IscsiTarget& target, const QString& srType)
    : AsyncOperation(connection, title, title, true), m_target(target), m_srType(srType)
{
    this->AddApiMethodToRoleCheck(this->isGfs2() ? "SR.probe_ext" : "SR.probe");
}

QString IscsiPopulateAction::coordinatorRef() const
{
    const QSharedPointer<Pool> pool = this->GetConnection()->GetCache()->GetPoolOfOne();
    if (!pool)
        throw std::runtime_error(tr("The connection to the pool was lost.").toStdString());
    return pool->GetMasterHostRef();
}

void IscsiPopulateAction::addTarget(QVariantMap& deviceConfig) const
{
    // The values of a device config are strings
    deviceConfig["target"] = this->m_target.host;
    deviceConfig["port"] = QString::number(this->m_target.port);
    if (!this->m_target.chapUsername.isEmpty())
    {
        deviceConfig["chapuser"] = this->m_target.chapUsername;
        deviceConfig["chappassword"] = this->m_target.chapPassword;
    }
}

QString IscsiPopulateAction::probeToFail(QVariantMap deviceConfig, const QStringList& expectedErrors, const QString& nothingFound)
{
    this->addTarget(deviceConfig);
    try
    {
        const QString task = XenAPI::SR::async_probe(this->GetSession(), this->coordinatorRef(), deviceConfig, "lvmoiscsi", QVariantMap());
        this->pollToCompletion(task);
    } catch (const Failure& failure)
    {
        // The code, a message from xapi, stdout, and then stderr, which has the XML
        const QStringList& error = failure.errorDescription();
        if (!expectedErrors.contains(error.value(0)))
            throw;
        if (error.value(3).trimmed().isEmpty())
            throw std::runtime_error(nothingFound.toStdString());
        return error.value(3);
    }

    throw std::runtime_error(tr("The server did not list what is on the iSCSI target.").toStdString());
}

QVariantList IscsiPopulateAction::probeExt(QVariantMap deviceConfig)
{
    this->addTarget(deviceConfig);
    deviceConfig["provider"] = "iscsi";
    try
    {
        return XenAPI::SR::probe_ext(this->GetSession(), this->coordinatorRef(), deviceConfig, this->m_srType, QVariantMap());
    } catch (const Failure& failure)
    {
        if (failure.errorDescription().size() < 2 || failure.errorDescription().first() != "ISCSILogin")
            throw;
        if (deviceConfig.contains("chapuser"))
            throw std::runtime_error(tr("Clustered (gfs2) storage with CHAP authentication is not supported.").toStdString());
        throw Failure(QString("SR_BACKEND_FAILURE_68"));
    }
}

void IscsiPopulateAction::throwBadResponse() const
{
    throw std::runtime_error(tr("The server '%1' gave a bad response to the query.").arg(this->m_target.host).toStdString());
}

IscsiPopulateIqnsAction::IscsiPopulateIqnsAction(XenConnection* connection, const IscsiTarget& target, const QString& srType)
    : IscsiPopulateAction(connection, tr("Scanning for IQNs on iSCSI target %1").arg(target.host), target, srType)
{
}

void IscsiPopulateIqnsAction::run()
{
    const QString nothingFound = tr("No IQNs were found on %1.").arg(this->m_target.host);
    QList<IscsiIqnInfo> iqns;
    const auto add = [this, &iqns](const QString& iqn, const QString& address, const QString& port)
    {
        if (iqn.isEmpty())
            return;
        IscsiIqnInfo info;
        info.targetIQN = iqn;
        info.ipAddress = address.isEmpty() ? this->m_target.host : withBracketsIfIPv6(address);
        info.port = toNumber<quint16>(port, IscsiTarget::DEFAULT_PORT);
        iqns.append(info);
    };

    if (this->isGfs2())
    {
        const QVariantList results = this->probeExt(QVariantMap());
        for (const QVariant& result : results)
        {
            const QVariantMap config = result.toMap().value("configuration").toMap();
            add(config.value("targetIQN").toString(), config.value("target").toString(), config.value("port").toString());
        }
    } else
    {
        QList<QHash<QString, QString>> targets;
        if (!readLists(this->probeToFail(QVariantMap(), {"SR_BACKEND_FAILURE_96"}, nothingFound), "iscsi-target-iqns", targets))
            this->throwBadResponse();
        for (const QHash<QString, QString>& target : targets)
            add(target.value("targetiqn"), target.value("ipaddress"), target.value("port"));
    }

    if (iqns.isEmpty())
        throw std::runtime_error(nothingFound.toStdString());

    // "*", all of them, goes to the end
    std::stable_sort(iqns.begin(), iqns.end(), [](const IscsiIqnInfo& a, const IscsiIqnInfo& b)
    {
        if ((a.targetIQN == "*") != (b.targetIQN == "*"))
            return b.targetIQN == "*";
        return Misc::NaturalCompare(a.targetIQN, b.targetIQN) < 0;
    });
    this->m_iqns = iqns;
}

IscsiPopulateLunsAction::IscsiPopulateLunsAction(XenConnection* connection, const IscsiTarget& target, const QString& targetIQN, const QString& srType)
    : IscsiPopulateAction(connection, tr("Scanning for LUNs on iSCSI target %1").arg(target.host), target, srType), m_targetIQN(targetIQN)
{
}

void IscsiPopulateLunsAction::run()
{
    const QString nothingFound = tr("No LUNs were found on %1.").arg(this->m_target.host);
    const QVariantMap deviceConfig{{"targetIQN", this->m_targetIQN}};
    QList<IscsiLunInfo> luns;
    const auto add = [&luns](const QString& scsiId, const QString& lunId, const QString& vendor, const QString& serial, const QString& size)
    {
        // Without it, nothing could be done with the LUN
        if (scsiId.isEmpty())
            return;
        IscsiLunInfo info;
        info.scsiId = scsiId;
        info.lunId = toNumber<int>(lunId, -1);
        info.vendor = vendor;
        info.serial = serial;
        info.size = toNumber<qint64>(size, -1);
        luns.append(info);
    };

    if (this->isGfs2())
    {
        const QVariantList results = this->probeExt(deviceConfig);
        for (const QVariant& result : results)
        {
            const QVariantMap extra = result.toMap().value("extra_info").toMap();
            add(result.toMap().value("configuration").toMap().value("SCSIid").toString(), extra.value("LUNid").toString(),
                extra.value("vendor").toString(), extra.value("serial").toString(), extra.value("size").toString());
        }
    } else
    {
        QList<QHash<QString, QString>> found;
        if (!readLists(this->probeToFail(deviceConfig, {"SR_BACKEND_FAILURE_107", "SR_BACKEND_FAILURE_87"}, nothingFound), "iscsi-target", found))
            this->throwBadResponse();
        for (const QHash<QString, QString>& lun : found)
            add(lun.value("scsiid"), lun.value("lunid"), lun.value("vendor"), lun.value("serial"), lun.value("size"));
    }

    if (luns.isEmpty())
        throw std::runtime_error(nothingFound.toStdString());

    std::stable_sort(luns.begin(), luns.end(), [](const IscsiLunInfo& a, const IscsiLunInfo& b) { return a.lunId < b.lunId; });
    this->m_luns = luns;
}
