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

#include "metricupdater.h"
#include "xen/network/connection.h"
#include "xen/session.h"
#include "xen/host.h"
#include "xencache.h"
#include <QXmlStreamReader>
#include <QDateTime>
#include <QSet>
#include <QUrl>
#include <QDebug>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QSslConfiguration>
#include "xen/network/certificatemanager.h"

// C# Equivalent: XenAdmin.XenSearch.MetricUpdater implementation
// C# Reference: xenadmin/XenModel/XenSearch/MetricUpdater.cs

MetricUpdater::MetricUpdater(XenConnection* connection)
    : QObject(connection), m_connection(connection), m_updateTimer(new QTimer(this)), m_networkManager(new QNetworkAccessManager(this)), m_running(false), m_paused(false)
{
    this->m_updateTimer->setInterval(UPDATE_INTERVAL_MS);
    connect(this->m_updateTimer, &QTimer::timeout, this, &MetricUpdater::updateMetrics);
    connect(this->m_networkManager, &QNetworkAccessManager::finished, this, &MetricUpdater::onNetworkReplyFinished);
}

MetricUpdater::~MetricUpdater()
{
    this->stop();
}

void MetricUpdater::start()
{
    if (this->m_running)
        return;

    //qDebug() << "MetricUpdater: Starting metric updates";
    this->m_running = true;
    this->m_paused = false;

    // Immediate first update
    this->updateMetrics();

    // Start periodic updates
    this->m_updateTimer->start();
}

void MetricUpdater::stop()
{
    if (!this->m_running)
        return;

    //qDebug() << "MetricUpdater: Stopping metric updates";
    this->m_running = false;
    this->m_paused = false;
    this->m_updateTimer->stop();

    QMutexLocker locker(&this->m_metricsMutex);
    this->m_metricsCache.clear();
    this->m_reportedBy.clear();
}

void MetricUpdater::pause()
{
    if (!this->m_running)
        return;

    //qDebug() << "MetricUpdater: Pausing updates";
    this->m_paused = true;
    this->m_updateTimer->stop();
}

void MetricUpdater::resume()
{
    if (!this->m_running || !this->m_paused)
        return;

    //qDebug() << "MetricUpdater: Resuming updates";
    this->m_paused = false;

    // Immediate update after resume
    this->updateMetrics();

    this->m_updateTimer->start();
}

void MetricUpdater::prod()
{
    if (!this->m_running)
        return;

    //qDebug() << "MetricUpdater: Forcing immediate update";

    // Reset timer and trigger immediate update
    this->m_updateTimer->stop();
    this->updateMetrics();

    if (!this->m_paused)
        this->m_updateTimer->start();
}

double MetricUpdater::getValue(const QString& objectType, const QString& objectUuid,
                               const QString& metricName) const
{
    QString key = QString("%1:%2").arg(objectType, objectUuid);

    QMutexLocker locker(&m_metricsMutex);

    return this->m_metricsCache.value(key).value(metricName, 0.0);
}

bool MetricUpdater::hasMetrics(const QString& objectType, const QString& objectUuid) const
{
    QString key = QString("%1:%2").arg(objectType, objectUuid);

    QMutexLocker locker(&this->m_metricsMutex);
    return !this->m_metricsCache.value(key).isEmpty();
}

void MetricUpdater::updateMetrics()
{
    if (!this->m_running || this->m_paused)
        return;

    if (!this->m_connection || !this->m_connection->IsConnected())
    {
        qDebug() << "MetricUpdater: Connection not available, skipping update";
        return;
    }

    this->fetchRrdData();
}

void MetricUpdater::fetchRrdData()
{
    // C# asks each server, as they only know the load of themselves and of their own VMs.
    // The coordinator may have another address from here than inside of the pool.
    QSet<QString> addresses{this->m_connection->GetHostname()};
    for (const QSharedPointer<Host>& host : this->m_connection->GetCache()->GetAll<Host>(XenObjectType::Host))
    {
        if (host && host->IsLive() && !host->IsMaster() && !host->GetAddress().isEmpty())
            addresses.insert(host->GetAddress());
    }

    {
        // Servers that have left or don't run any more
        QMutexLocker locker(&this->m_metricsMutex);
        for (auto it = this->m_reportedBy.begin(); it != this->m_reportedBy.end();)
        {
            if (addresses.contains(it.value()))
            {
                ++it;
                continue;
            }
            this->m_metricsCache.remove(it.key());
            it = this->m_reportedBy.erase(it);
        }
    }

    for (const QString& address : addresses)
    {
        const QUrl url = RrdUrl(this->m_connection, address);
        if (url.isEmpty())
        {
            qDebug() << "MetricUpdater: Failed to build RRD URL";
            return;
        }

        QNetworkRequest request(url);
        request.setHeader(QNetworkRequest::UserAgentHeader, "XenAdmin-Qt/1.0");
        request.setTransferTimeout(REQUEST_TIMEOUT_MS); // Some may not be reachable from here
        QNetworkReply* reply = this->m_networkManager->get(request);
        // Certificate errors go through the trust check (C# SSL.ValidateServerCertificate)
        XenCertificateManager::instance()->GuardReply(reply, address);
        reply->setProperty("address", address);
    }
}

QUrl MetricUpdater::RrdUrl(XenConnection* connection, const QString& address)
{
    // C# Equivalent: GetUri(Session session, Host host)
    // C# Reference: MetricUpdater.cs lines 343-353
    if (!connection || !connection->GetSession() || connection->GetSession()->GetSessionID().isEmpty())
        return QUrl();

    // From 10 seconds ago by the server's clock, to be sure that there are values
    const qint64 start = QDateTime::currentSecsSinceEpoch() - connection->GetServerTimeOffsetSeconds() - 10;

    QUrl url;
    url.setScheme(connection->GetPort() == 443 ? "https" : "http");
    url.setHost(address);
    url.setPort(connection->GetPort());
    url.setPath("/rrd_updates");
    // The colon of the session ("OpaqueRef:...") must not be encoded
    url.setQuery(QString("session_id=%1&start=%2&cf=AVERAGE&interval=%3&host=true")
                     .arg(connection->GetSession()->GetSessionID()).arg(start).arg(RRD_INTERVAL_SECONDS));
    return url;
}

bool MetricUpdater::ParseRrd(const QByteArray& xmlData, QHash<QString, QMap<QString, double>>& values)
{
    // C# Equivalent: AllValues(Stream httpstream)
    // C# Reference: MetricUpdater.cs lines 192-226
    //
    // XML Format:
    // <xport>
    //   <meta>
    //     <legend>
    //       <entry>AVERAGE:host:uuid:cpu0</entry>
    //       <entry>AVERAGE:vm:uuid:memory</entry>
    //       ...
    //     </legend>
    //   </meta>
    //   <data>
    //     <row>
    //       <v>0.123</v>  <!-- value for first entry -->
    //       <v>1234567</v>  <!-- value for second entry -->
    //       ...
    //     </row>
    //   </data>
    // </xport>

    QXmlStreamReader xml(xmlData);
    QStringList metricKeys;

    QString currentElement;
    int valueIndex = 0;

    while (!xml.atEnd())
    {
        xml.readNext();

        if (xml.isStartElement())
        {
            currentElement = xml.name().toString();

            if (currentElement == "row")
                valueIndex = 0;
        } else if (xml.isCharacters() && !xml.isWhitespace())
        {
            QString text = xml.text().toString().trimmed();
            if (text.isEmpty())
                continue;

            if (currentElement == "entry")
            {
                // Add metric key from legend
                metricKeys.append(text);
            } else if (currentElement == "v")
            {
                // Parse metric value
                if (valueIndex < metricKeys.size())
                {
                    QString key = metricKeys[valueIndex];
                    bool ok;
                    double value = text.toDouble(&ok);

                    if (ok)
                    {
                        // Parse key: "AVERAGE:host:uuid:metric_name" or "AVERAGE:vm:uuid:metric_name"
                        QStringList parts = key.split(':');
                        if (parts.size() >= 4)
                        {
                            QString objectType = parts[1].toLower(); // "host" or "vm"
                            QString uuid = parts[2];
                            QString metricName = parts.mid(3).join(':'); // Handle metrics with ':' in name

                            values[objectType + ":" + uuid][metricName] = value;
                        }
                    }

                    valueIndex++;
                }
            }
        }
    }

    if (xml.hasError())
    {
        qWarning() << "MetricUpdater: XML parsing error:" << xml.errorString();
        return false;
    }

    if (metricKeys.isEmpty())
        qWarning() << "MetricUpdater: No legend entries found in RRD response";
    return true;
}

void MetricUpdater::onNetworkReplyFinished(QNetworkReply* reply)
{
    reply->deleteLater();
    if (!this->m_running)
        return;

    const QString address = reply->property("address").toString();
    if (reply->error() != QNetworkReply::NoError)
    {
        qWarning() << "MetricUpdater: No load figures from" << address << ":" << reply->errorString();
        return;
    }

    QHash<QString, QMap<QString, double>> values;
    if (!ParseRrd(reply->readAll(), values))
        return;

    {
        QMutexLocker locker(&this->m_metricsMutex);
        for (auto it = this->m_reportedBy.begin(); it != this->m_reportedBy.end();)
        {
            if (it.value() != address || values.contains(it.key()))
            {
                ++it;
                continue;
            }
            this->m_metricsCache.remove(it.key());
            it = this->m_reportedBy.erase(it);
        }
        for (auto it = values.constBegin(); it != values.constEnd(); ++it)
        {
            this->m_metricsCache[it.key()] = it.value();
            this->m_reportedBy[it.key()] = address; // A VM may have moved
        }
    }
    emit this->metricsUpdated();
}
