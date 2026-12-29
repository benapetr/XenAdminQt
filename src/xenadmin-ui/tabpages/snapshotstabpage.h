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

#ifndef SNAPSHOTSTABPAGE_H
#define SNAPSHOTSTABPAGE_H

#include "basetabpage.h"
#include "../controls/snapshottreeview.h"
#include "xenlib/operations/operationmanager.h"
#include "xenlib/xen/asyncoperation.h"

QT_BEGIN_NAMESPACE
namespace Ui
{
    class SnapshotsTabPage;
}
QT_END_NAMESPACE

class VM;
class XenObject;

class SnapshotsTabPage : public BaseTabPage
{
    Q_OBJECT

    public:
        explicit SnapshotsTabPage(QWidget* parent = nullptr);
        ~SnapshotsTabPage();

        QString GetTitle() const override
        {
            return "Snapshots";
        }
        Type GetType() const override
        {
            return Type::Snapshots;
        }
        bool IsApplicableForObjectType(XenObjectType objectType) const override;

    protected:
        void refreshContent() override;

    private slots:
        void onTakeSnapshot();
        void onDeleteSnapshot();
        void onRevertToSnapshot();
        void onSnapshotSelectionChanged();
        void onCacheObjectChanged(QSharedPointer<XenObject> object);
        void onSnapshotContextMenu(const QPoint& pos);
        void onScheduledSnapshotsToggled();
        void onVmssLinkClicked();
        void onOperationRecordUpdated(OperationManager::OperationRecord* record);

    private:
        enum class SnapshotsView
        {
            TreeView = 0,
            ListView = 1
        };

        void removeObject() override;
        void updateObject() override;
        void revertToSnapshot(const QString& snapshotRef);
        QString selectedSnapshotRef(QString* snapshotName = nullptr) const;
        void setViewMode(SnapshotsView view);
        SnapshotsView currentViewMode() const;
        void refreshVmssPanel();
        bool shouldShowSnapshot(const QSharedPointer<VM>& snapshot) const;
        bool isScheduledSnapshot(const QSharedPointer<VM>& snapshot) const;
        bool cacheObjectAffectsSnapshots(const QSharedPointer<XenObject>& object) const;
        void addCurrentStateIcon(SnapshotIcon* parentIcon);
        void buildSnapshotTree(const QString& snapshotRef, SnapshotIcon* parentIcon, const QHash<QString, QSharedPointer<VM>>& snapshots, const QMultiHash<QString, QString>& childrenByParent);
        void updateDetailsPanel(bool force = false);
        void showDisabledDetails();
        void showDetailsForSnapshot(const QSharedPointer<VM>& snapshot, bool force);
        void showDetailsForMultiple(const QList<QSharedPointer<VM>>& snapshots);
        QList<QString> selectedSnapshotRefs() const;
        bool canDeleteSnapshots(const QList<QString>& snapshotRefs) const;
        void updateSpinningIcon();
        bool isSpinningActionForCurrentVm(AsyncOperation* operation, QString* message) const;
        qint64 snapshotSizeBytes(const QSharedPointer<VM>& snapshot) const;
        QString formatSize(qint64 bytes) const;
        QPixmap noScreenshotPixmap() const;
        //! Shows the screenshot stored in a blob, loading it in the background; none if empty
        void showScreenshot(const QString& blobRef);

        Ui::SnapshotsTabPage* ui;
        void populateSnapshotTree();
        void updateButtonStates();

        QAction* m_treeViewAction = nullptr;
        QAction* m_listViewAction = nullptr;
        QAction* m_scheduledSnapshotsAction = nullptr;
        QAction* m_sortByTypeAction = nullptr;
        QAction* m_sortByNameAction = nullptr;
        QAction* m_sortByCreatedAction = nullptr;
        QAction* m_sortBySizeAction = nullptr;
        bool m_showScheduledSnapshots = true;

        QSharedPointer<VM> m_vm;

        QString m_shownScreenshotRef; // Blob of the selected snapshot
        QString m_screenshotRef;      // Blob that m_screenshot is, or is being, loaded from
        QPixmap m_screenshot;

        static QHash<QString, SnapshotsView> s_viewByVmRef;
};

#endif // SNAPSHOTSTABPAGE_H
