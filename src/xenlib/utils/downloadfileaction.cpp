/*
 * Copyright (c) 2025, Petr Bena <petr@bena.rocks>
 * All rights reserved.
 */

#include "downloadfileaction.h"

#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>

DownloadFileAction::DownloadFileAction(const QUrl& sourceUrl,
                                       const QString& destPath,
                                       QObject* parent)
    : AsyncOperation(tr("Download"),
                     tr("Downloading %1...").arg(sourceUrl.fileName().isEmpty()
                         ? sourceUrl.toString()
                         : sourceUrl.fileName()),
                     parent)
    , m_sourceUrl(sourceUrl)
    , m_destPath(destPath)
{
}

void DownloadFileAction::run()
{
    this->SetCanCancel(true);

    QFile out(this->m_destPath);
    if (!out.open(QIODevice::WriteOnly))
    {
        this->setError(tr("Cannot create %1: %2").arg(this->m_destPath, out.errorString()));
        this->setState(Failed);
        return;
    }

    QNetworkAccessManager manager;
    QNetworkRequest request(this->m_sourceUrl);
    request.setHeader(QNetworkRequest::UserAgentHeader, "XenAdminQt/1.0");

    QEventLoop loop;
    QTimer cancelTimer;
    cancelTimer.setInterval(100);

    QNetworkReply* reply = manager.get(request);

    // A full disk must not end in a truncated file that looks complete
    QString writeError;
    auto save = [&out, &writeError, reply]()
    {
        const QByteArray data = reply->readAll();
        if (writeError.isEmpty() && out.write(data) != data.size())
            writeError = out.errorString();
    };

    // The action itself lives in the GUI thread. The loop is the context of these connections, so
    // that they run here, where the reply is, and never after this function has returned.
    connect(reply, &QNetworkReply::readyRead, &loop, [&save, &writeError, reply]()
    {
        save();
        if (!writeError.isEmpty())
            reply->abort();
    });

    connect(reply, &QNetworkReply::downloadProgress, &loop, [this](qint64 received, qint64 total)
    {
        if (total > 0)
            this->setPercentCompleteSafe(qBound(0, static_cast<int>((received * 100) / total), 99));
        this->setDescriptionSafe(tr("Downloading %1 (%2/%3 bytes)...")
                                 .arg(this->m_sourceUrl.fileName())
                                 .arg(received)
                                 .arg(total));
    });

    connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    connect(&cancelTimer, &QTimer::timeout, &loop, [this, reply]()
    {
        if (this->IsCancelRequested())
            reply->abort();
    });

    cancelTimer.start();
    loop.exec();
    cancelTimer.stop();

    const QNetworkReply::NetworkError err = reply->error();
    const QString errStr = reply->errorString();
    if (err == QNetworkReply::NoError)
        save();
    if (writeError.isEmpty() && !out.flush())
        writeError = out.errorString();
    out.close();

    if (this->IsCancelRequested())
    {
        QFile::remove(this->m_destPath);
        this->setState(Cancelled);
        return;
    }

    if (!writeError.isEmpty())
    {
        QFile::remove(this->m_destPath);
        this->setError(tr("Cannot write to %1: %2").arg(this->m_destPath, writeError));
        this->setState(Failed);
        return;
    }

    if (err != QNetworkReply::NoError)
    {
        QFile::remove(this->m_destPath);
        this->setError(tr("Download failed: %1").arg(errStr));
        this->setState(Failed);
        return;
    }

    if (QFileInfo(this->m_destPath).size() == 0)
    {
        QFile::remove(this->m_destPath);
        this->setError(tr("Download failed: empty response"));
        this->setState(Failed);
        return;
    }

    this->setPercentCompleteSafe(100);
    this->setState(Completed);
}
