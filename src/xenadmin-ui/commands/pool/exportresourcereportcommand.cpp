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

#include "exportresourcereportcommand.h"
#include "../../mainwindow.h"
#include "../../settingsmanager.h"
#include "xenlib/xen/actions/pool/exportresourcereportaction.h"
#include "xenlib/xen/network/connection.h"
#include "xenlib/xen/xenobject.h"
#include <QDesktopServices>
#include <QFileDialog>
#include <QFileInfo>
#include <QUrl>

ExportResourceReportCommand::ExportResourceReportCommand(MainWindow* mainWindow, QObject* parent) : Command(mainWindow, parent)
{
}

QString ExportResourceReportCommand::MenuText() const
{
    return tr("E&xport Resource Data...");
}

XenConnection* ExportResourceReportCommand::selectedConnection() const
{
    XenConnection* connection = nullptr;
    for (const QSharedPointer<XenObject>& object : this->getSelectedObjects())
    {
        if (!object || !object->GetConnection() || (connection && object->GetConnection() != connection))
            return nullptr;
        connection = object->GetConnection();
    }
    return connection;
}

bool ExportResourceReportCommand::CanRun() const
{
    XenConnection* connection = this->selectedConnection();
    return connection && connection->IsConnected();
}

void ExportResourceReportCommand::Run()
{
    if (!this->CanRun())
        return;

    const QString xlsxFilter = tr("Excel files (*.xlsx)");
    const QString csvFilter = tr("CSV files (*.csv)");
    QFileDialog dialog(MainWindow::instance(), tr("Export Resource Data"));
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setNameFilters({xlsxFilter, csvFilter});
    dialog.setDefaultSuffix("xlsx");
    connect(&dialog, &QFileDialog::filterSelected, &dialog, [&dialog, csvFilter](const QString& filter)
    {
        dialog.setDefaultSuffix(filter == csvFilter ? "csv" : "xlsx");
    });
    if (dialog.exec() != QDialog::Accepted || dialog.selectedFiles().isEmpty())
        return;

    // The connection may have ended while the dialog was open
    XenConnection* connection = this->selectedConnection();
    if (!connection || !connection->IsConnected())
        return;

    // The extension decides, as Excel doesn't open a file whose content is something else
    const QString fileName = dialog.selectedFiles().first();
    const QString suffix = QFileInfo(fileName).suffix().toLower();
    const bool csv = suffix == "csv" || (suffix != "xlsx" && dialog.selectedNameFilter() == csvFilter);
    ExportResourceReportAction* action = new ExportResourceReportAction(connection, fileName,
        csv ? ExportResourceReportAction::Format::Csv : ExportResourceReportAction::Format::Xlsx, SettingsManager::instance().GetShowHiddenObjects());
    connect(action, &AsyncOperation::completed, MainWindow::instance(), [fileName]() { QDesktopServices::openUrl(QUrl::fromLocalFile(fileName)); });
    action->RunAsync(true);
}
