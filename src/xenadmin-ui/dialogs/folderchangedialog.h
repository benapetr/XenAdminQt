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

#ifndef FOLDERCHANGEDIALOG_H
#define FOLDERCHANGEDIALOG_H

#include <QDialog>

class QRadioButton;
class QTreeWidget;
class QPushButton;
class QTreeWidgetItem;
class XenConnection;
class AsyncOperation;

class FolderChangeDialog : public QDialog
{
    Q_OBJECT

    public:
        explicit FolderChangeDialog(XenConnection* connection, const QString& originalFolderPath, QWidget* parent = nullptr);

        QString SelectedFolderPath() const;
        bool FolderChanged() const;

    private slots:
        void onRadioChanged();
        void onSelectionChanged();
        void onNewFolder();
        void onRenameFolder();
        void onDeleteFolder();

    private:
        //! Runs them one after another; false if one failed or was cancelled
        bool runActions(const QList<AsyncOperation*>& actions);
        void populateTree();
        QTreeWidgetItem* selectedItem() const;
        void selectPath(const QString& path);
        QTreeWidgetItem* ensurePathNode(const QString& path);
        void updateActionButtons();

        XenConnection* m_connection = nullptr;
        QString m_originalFolderPath;

        QRadioButton* m_noneRadio = nullptr;
        QRadioButton* m_chooseRadio = nullptr;
        QTreeWidget* m_tree = nullptr;
        QPushButton* m_okButton = nullptr;
        QPushButton* m_newButton = nullptr;
        QPushButton* m_renameButton = nullptr;
        QPushButton* m_deleteButton = nullptr;
};

#endif // FOLDERCHANGEDIALOG_H
