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

#include "exportresourcereportaction.h"
#include "../../host.h"
#include "../../network/certificatemanager.h"
#include "../../network/connection.h"
#include "../../resourcereport.h"
#include "../../../metricupdater.h"
#include "../../../xencache.h"
#include <QElapsedTimer>
#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSaveFile>
#include <QTimer>
#include <limits>

namespace
{
    const int kMetricsTimeoutMs = 15000;
    const int kMetricsProgress = 50;
}

ExportResourceReportAction::ExportResourceReportAction(XenConnection* connection, const QString& fileName, Format format, bool showHiddenObjects,
                                                       QObject* parent)
    : AsyncOperation(connection, tr("Exporting pool resource list from '%1'").arg(connection ? connection->GetName() : QString()),
                     tr("Preparing to export"), parent),
      m_fileName(fileName), m_format(format), m_showHiddenObjects(showHiddenObjects)
{
    this->SetSafeToExit(false);
}

void ExportResourceReportAction::fetchMetrics()
{
    QNetworkAccessManager manager;
    QList<QNetworkReply*> replies;
    for (const QSharedPointer<Host>& host : this->GetConnection()->GetCache()->GetAll<Host>(XenObjectType::Host))
    {
        if (!host || !host->IsLive())
            continue;

        // The coordinator may have another address from here than inside of the pool
        const QString address = host->IsMaster() ? this->GetConnection()->GetHostname() : host->GetAddress();
        const QUrl url = MetricUpdater::RrdUrl(this->GetConnection(), address);
        if (address.isEmpty() || !url.isValid())
            continue;
        QNetworkReply* reply = manager.get(QNetworkRequest(url));
        XenCertificateManager::instance()->GuardReply(reply, address);
        replies.append(reply);
    }

    QElapsedTimer elapsed;
    elapsed.start();
    QEventLoop loop;
    QTimer timer;
    QObject::connect(&manager, &QNetworkAccessManager::finished, &loop, &QEventLoop::quit);
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    timer.start(200); // Notices when the user cancels
    auto pending = [&replies]() { return std::any_of(replies.begin(), replies.end(), [](QNetworkReply* reply) { return !reply->isFinished(); }); };
    while (pending() && !this->IsCancelled() && elapsed.elapsed() < kMetricsTimeoutMs)
        loop.exec();

    for (QNetworkReply* reply : replies)
    {
        if (reply->isFinished() && reply->error() == QNetworkReply::NoError)
            MetricUpdater::ParseRrd(reply->readAll(), this->m_metrics);
        else
            qWarning() << "ExportResourceReportAction: no load data from" << reply->url().host() << reply->errorString();
        reply->disconnect();
        reply->abort();
    }
}

void ExportResourceReportAction::run()
{
    this->SetDescription(tr("Exporting..."));
    this->fetchMetrics();
    if (this->IsCancelled())
        throw CancelledException();
    this->SetPercentComplete(kMetricsProgress);

    ResourceReport report(this->GetConnection(), [this](const QString& type, const QString& uuid, const QString& metric)
    {
        return this->m_metrics.value(type + ":" + uuid).value(metric, std::numeric_limits<double>::quiet_NaN());
    }, this->m_showHiddenObjects);
    if (!report.Collect([this](int percent)
        {
            this->SetPercentComplete(kMetricsProgress + (95 - kMetricsProgress) * percent / 100);
            return !this->IsCancelled();
        }))
        throw CancelledException();

    // A file that is there already is only replaced once all is written
    const QByteArray content = this->m_format == Format::Csv ? report.ToCsv() : report.ToXlsx();
    QSaveFile file(this->m_fileName);
    if (!file.open(QIODevice::WriteOnly) || file.write(content) != content.size() || !file.commit())
    {
        this->SetDescription(tr("Export failed"));
        throw std::runtime_error(tr("The file '%1' could not be written: %2").arg(this->m_fileName, file.errorString()).toStdString());
    }
    this->SetDescription(tr("Exported"));
}
