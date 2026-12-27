/*
 * Copyright (c) 2025, Petr Bena <petr@bena.rocks>
 * All rights reserved.
 */

#ifndef DOWNLOADFILEACTION_H
#define DOWNLOADFILEACTION_H

#include "../xen/asyncoperation.h"
#include <QUrl>

class XENLIB_EXPORT DownloadFileAction : public AsyncOperation
{
    public:
        explicit DownloadFileAction(const QUrl& sourceUrl,
                                    const QString& destPath,
                                    QObject* parent = nullptr);

        QString OutputPath() const { return this->m_destPath; }

    protected:
        void run() override;
        bool needsSession() const override { return false; } // No server is involved

    private:
        QUrl m_sourceUrl;
        QString m_destPath;
};

#endif // DOWNLOADFILEACTION_H
