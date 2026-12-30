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

#ifndef GENERALTABPAGE_H
#define GENERALTABPAGE_H

#include "basetabpage.h"
#include <QPointer>
#include "controls/pdsection.h"
#include <QAction>
#include <QHash>
#include <QList>

QT_BEGIN_NAMESPACE
namespace Ui
{
    class GeneralTabPage;
}
QT_END_NAMESPACE

/**
 * General tab page showing basic information about any Xen object.
 * This tab is applicable to all object types and displays common properties
 * like name, description, UUID, and type-specific information.
 */
class GeneralTabPage : public BaseTabPage
{
    Q_OBJECT

    public:
        explicit GeneralTabPage(QWidget* parent = nullptr);
        ~GeneralTabPage();

        QString GetTitle() const override
        {
            return "General";
        }
        Type GetType() const override
        {
            return Type::General;
        }
        QString HelpID() const override
        {
            return "TabPageGeneral";
        }
        bool IsApplicableForObjectType(XenObjectType objectType) const override;

    protected:
        void refreshContent() override;
        bool isRelated(XenObjectType type, const QString& ref) const override;

    private:
        Ui::GeneralTabPage* ui;
        QList<PDSection*> m_sections;
        QHash<QString, QList<PDSection*>> m_expandedSections;
        QAction* m_propertiesAction;
        //! Context menu actions made for the current rows; released when the rows are rebuilt
        QList<QPointer<QObject>> m_rowMenuObjects;

        void clearProperties();
        //! An action owned by the current rows (see m_rowMenuObjects)
        QAction* createRowAction(const QString& text);
        void addTagsRow(const QList<QAction*>& propertiesMenu);
        void addCertificateVerificationRow(const QString& key);
        void addFolderRow(const QList<QAction*>& propertiesMenu);
        void addProperty(PDSection* section, const QString& label, const QString& value, const QList<QAction*>& contextMenuItems = QList<QAction*>());
        void addPropertyByKey(PDSection* section, const QString& key, const QString& value, const QList<QAction*>& contextMenuItems = QList<QAction*>());
        void showSectionIfNotEmpty(PDSection* section);
        void updateExpandCollapseButtons();
        void toggleExpandedState(bool expandAll);
        void applyExpandedState();
        QString friendlyName(const QString& key) const;
        void openPropertiesDialog();
        void populateVMProperties();
        void populateHostProperties();
        void populatePoolProperties();
        void populateSRProperties();
        void populateNetworkProperties();

        void populateCustomFieldsSection();
        void populateBootOptionsSection();
        void populateHighAvailabilitySection();
        void populateMultipathBootSection();
        void populateVcpusSection();
        void populateDockerInfoSection();
        void populateReadCachingSection();
        void populateDeviceSecuritySection();
        void populateCertificateSection();

        // Host section population methods
        void populateGeneralSection();
        void populateBIOSSection();
        void populateManagementInterfacesSection();
        void populateMemorySection();
        void populateCPUSection();
        void populateVersionSection();

        // SR section population methods (C# GenerateStatusBox, GenerateMultipathBox)
        void populateStatusSection();
        void populateMultipathingSection();

    private slots:
        void onExpandAllClicked();
        void onCollapseAllClicked();
        void onSectionExpandedChanged(PDSection* section);
};

#endif // GENERALTABPAGE_H
