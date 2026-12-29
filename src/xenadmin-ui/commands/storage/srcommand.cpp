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

#include "srcommand.h"
#include "xen/sr.h"
#include "../../mainwindow.h"
#include <QMessageBox>
#include <QPushButton>

SRCommand::SRCommand(MainWindow* mainWindow, QObject* parent) : Command(mainWindow, parent)
{
}

QSharedPointer<SR> SRCommand::getSR() const
{
    QSharedPointer<XenObject> xo = this->GetObject();
    if (!xo || xo->GetObjectType() != XenObjectType::SR)
        return QSharedPointer<SR>();

    return qSharedPointerDynamicCast<SR>(xo);
}

QList<QSharedPointer<SR>> SRCommand::getSRs(const std::function<bool(const SR&)>& canRun) const
{
    QList<QSharedPointer<SR>> srs;
    const QList<QSharedPointer<XenObject>> objects = this->getSelectedObjects();
    for (const QSharedPointer<XenObject>& object : objects)
    {
        const QSharedPointer<SR> sr = qSharedPointerDynamicCast<SR>(object);
        if (!sr)
            return {};
        if (canRun(*sr))
            srs.append(sr);
    }
    return srs;
}

bool SRCommand::canRemove(const SR& sr, const QString& operation)
{
    return !sr.HasRunningVMs() && sr.AllowedOperations().contains(operation);
}

bool SRCommand::confirmRemoval(const QList<QSharedPointer<SR>>& srs, const QString& title, const QString& question,
                               const QString& consequences, const QString& yesText) const
{
    QStringList lines{question};
    if (srs.size() > 1)
    {
        QStringList names;
        for (const QSharedPointer<SR>& sr : srs)
            names << sr->GetName();
        lines << names.join("\n");
    }
    if (this->getSelectedObjects().size() > srs.size())
        lines << tr("This isn't possible for the other selected storage repositories at the moment. They will not be changed.");
    lines << consequences << tr("This action is final and unrecoverable.");

    QMessageBox box(QMessageBox::Warning, title, lines.join("\n\n"), QMessageBox::Yes | QMessageBox::No, MainWindow::instance());
    box.setTextFormat(Qt::PlainText);
    box.button(QMessageBox::Yes)->setText(yesText);
    box.setDefaultButton(QMessageBox::No);
    return box.exec() == QMessageBox::Yes;
}

QString SRCommand::getSelectedSRRef() const
{
    if (this->getSelectedObjectType() != XenObjectType::SR)
        return QString();

    return this->getSelectedObjectRef();
}

QString SRCommand::getSelectedSRName() const
{
    if (this->getSelectedObjectType() != XenObjectType::SR)
        return QString();

    QSharedPointer<SR> sr = this->getSR();
    if (!sr)
        return QString();

    return sr->GetName();
}
