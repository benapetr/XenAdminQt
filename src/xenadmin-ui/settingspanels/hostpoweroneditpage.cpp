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

#include "hostpoweroneditpage.h"
#include "ui_hostpoweroneditpage.h"
#include "xenlib/xen/actions/host/savepoweronsettingsaction.h"
#include "xenlib/xen/actions/delegatedasyncoperation.h"
#include "xenlib/xen/xenapi/xenapi_Secret.h"
#include "xenlib/xen/apiversion.h"
#include "xenlib/xen/host.h"
#include "xenlib/xencache.h"
#include "xenlib/utils/misc.h"
#include "xenlib/xen/network/connection.h"
#include "xenlib/xen/session.h"
#include "xenlib/xen/xenobject.h"
#include <QMessageBox>
#include <QAbstractButton>
#include <QApplication>
#include <QHostAddress>
#include <QTableWidgetItem>
#include <QToolTip>
#include <algorithm>
#include <memory>

// PowerOnMode methods are moved to a separate helper since they're shared with action
namespace
{
    QString powerOnModeToString(const PowerOnMode& mode)
    {
        return mode.toString();
    }
    
    QString powerOnModeFriendlyName(const PowerOnMode& mode)
    {
        switch (mode.type)
        {
            case PowerOnMode::Disabled: return HostPowerONEditPage::tr("Disabled");
            case PowerOnMode::WakeOnLAN: return HostPowerONEditPage::tr("Wake-on-LAN");
            case PowerOnMode::iLO: return "iLO";
            case PowerOnMode::DRAC: return "DRAC";
            case PowerOnMode::Custom: return mode.customMode.isEmpty() ? HostPowerONEditPage::tr("Custom") : mode.customMode;
        }
        return HostPowerONEditPage::tr("Unknown");
    }
    
    PowerOnMode powerOnModeFromHostData(const QVariantMap& powerOnConfig, const QString& powerOnModeStr)
    {
        PowerOnMode mode;
        
        if (powerOnModeStr.isEmpty())
        {
            mode.type = PowerOnMode::Disabled;
        } else if (powerOnModeStr == "wake-on-lan")
        {
            mode.type = PowerOnMode::WakeOnLAN;
        } else if (powerOnModeStr == "iLO")
        {
            mode.type = PowerOnMode::iLO;
            mode.ipAddress = powerOnConfig.value("power_on_ip").toString();
            mode.username = powerOnConfig.value("power_on_user").toString();
            mode.passwordSecretUuid = powerOnConfig.value("power_on_password_secret").toString();
        } else if (powerOnModeStr == "DRAC")
        {
            mode.type = PowerOnMode::DRAC;
            mode.ipAddress = powerOnConfig.value("power_on_ip").toString();
            mode.username = powerOnConfig.value("power_on_user").toString();
            mode.passwordSecretUuid = powerOnConfig.value("power_on_password_secret").toString();
        } else
        {
            mode.type = PowerOnMode::Custom;
            mode.customMode = powerOnModeStr;
            // Load custom config
            for (auto it = powerOnConfig.begin(); it != powerOnConfig.end(); ++it)
            {
                mode.customConfig[it.key()] = it.value().toString();
            }
            mode.passwordSecretUuid = powerOnConfig.value("power_on_password_secret").toString();
        }
        
        return mode;
    }
}

// HostPowerONEditPage implementation
HostPowerONEditPage::HostPowerONEditPage(QWidget *parent)
    : IEditPage(parent)
    , ui(new Ui::HostPowerONEditPage)
    , m_programmaticUpdate(false)
    , m_loaded(false)
    , m_validationWidget(nullptr)
{
    this->ui->setupUi(this);
    
    // Connect radio button signals
    connect(this->ui->radioDisabled, &QRadioButton::toggled, this, &HostPowerONEditPage::onRadioDisabledToggled);
    connect(this->ui->radioWakeOnLAN, &QRadioButton::toggled, this, &HostPowerONEditPage::onRadioWakeOnLANToggled);
    connect(this->ui->radioILO, &QRadioButton::toggled, this, &HostPowerONEditPage::onRadioILOToggled);
    connect(this->ui->radioDRAC, &QRadioButton::toggled, this, &HostPowerONEditPage::onRadioDRACToggled);
    connect(this->ui->radioCustom, &QRadioButton::toggled, this, &HostPowerONEditPage::onRadioCustomToggled);
    
    // Connect text field signals
    connect(this->ui->textInterface, &QLineEdit::textChanged, this, &HostPowerONEditPage::onTextInterfaceChanged);
    connect(this->ui->textUser, &QLineEdit::textChanged, this, &HostPowerONEditPage::onTextUserChanged);
    connect(this->ui->textPassword, &QLineEdit::textChanged, this, &HostPowerONEditPage::onTextPasswordChanged);
    connect(this->ui->textCustomMode, &QLineEdit::textChanged, this, &HostPowerONEditPage::onTextCustomModeChanged);
    
    // Connect table signals
    connect(this->ui->tableCustomParams, &QTableWidget::cellChanged, this, &HostPowerONEditPage::onCustomParamsCellChanged);
    
    // Initialize table
    this->ui->tableCustomParams->horizontalHeader()->setStretchLastSection(true);
    
    this->ui->tableHosts->horizontalHeader()->setStretchLastSection(true);
    connect(this->ui->tableHosts, &QTableWidget::itemSelectionChanged, this, &HostPowerONEditPage::showSelectedMode);
    connect(this->ui->buttonSelectAll, &QPushButton::clicked, this->ui->tableHosts, &QTableWidget::selectAll);

    // Default to disabled mode
    this->ui->radioDisabled->setChecked(true);
    this->updateUIForMode(PowerOnMode::Disabled);
}

HostPowerONEditPage::~HostPowerONEditPage()
{
    delete this->ui;
}

QString HostPowerONEditPage::GetText() const
{
    return tr("Power On");
}

QString HostPowerONEditPage::GetSubText() const
{
    QStringList modes;
    for (const HostMode& host : this->m_hosts)
        modes.append(powerOnModeFriendlyName(host.current));
    modes.removeDuplicates();
    return modes.size() > 1 ? tr("Mixed") : modes.value(0);
}

QIcon HostPowerONEditPage::GetImage() const
{
    // Matches C# Images.StaticImages._001_PowerOn_h32bit_16
    return QIcon(":/icons/power_on.png");
}

void HostPowerONEditPage::SetXenObject(QSharedPointer<XenObject> object,
                                       const QVariantMap& objectDataBefore,
                                       const QVariantMap& objectDataCopy)
{
    this->m_object = object;
    this->m_hosts.clear();
    this->m_objectDataBefore = objectDataBefore;
    this->m_objectDataCopy = objectDataCopy;
    this->m_loaded = false;
    this->setEnabled(true);
    const int loadRequest = ++this->m_loadRequest;

    const auto addHost = [this](const QString& ref, const QString& name, const QVariantMap& data)
    {
        PowerOnMode mode = powerOnModeFromHostData(data.value("power_on_config").toMap(), data.value("power_on_mode").toString());
        // C# defensively disables iLO on Stockholm+.
        if (mode.type == PowerOnMode::iLO && !this->ui->radioILO->isVisibleTo(this))
            mode = PowerOnMode();
        this->m_hosts.append({ref, name, mode, mode});
    };

    this->ui->radioILO->setVisible(!(this->connection() && this->connection()->GetSession() &&
                                     this->connection()->GetSession()->ApiVersionMeets(APIVersion::API_2_15)));

    const bool isPool = object && object->GetObjectType() == XenObjectType::Pool;
    if (isPool)
    {
        const QList<QSharedPointer<Host>> hosts = object->GetCache()->GetAll<Host>(XenObjectType::Host);
        for (const QSharedPointer<Host>& host : hosts)
            addHost(host->OpaqueRef(), host->GetName(), host->GetData());
        std::sort(this->m_hosts.begin(), this->m_hosts.end(), [](const HostMode& a, const HostMode& b) { return Misc::NaturalCompare(a.name, b.name) < 0; });
    } else if (object && object->GetObjectType() == XenObjectType::Host)
    {
        addHost(object->OpaqueRef(), object->GetName(), objectDataCopy);
    }

    this->ui->labelServer->setVisible(!isPool);
    this->ui->labelPool->setVisible(isPool);
    this->ui->hostsWidget->setVisible(isPool);
    this->fillHostsTable();

    // C# Host.PowerOnMode.Load also reads the password from its secret
    const bool hasPasswords = std::any_of(this->m_hosts.cbegin(), this->m_hosts.cend(), [](const HostMode& host) { return !host.original.passwordSecretUuid.isEmpty(); });
    if (!hasPasswords || !this->connection() || !this->connection()->GetSession())
    {
        this->m_loaded = !this->m_hosts.isEmpty();
        emit this->populated();
        return;
    }
    this->loadPasswords(loadRequest);
}

void HostPowerONEditPage::fillHostsTable()
{
    // The page is also filled again when the pool changes
    QStringList selected;
    for (QTableWidgetItem* item : this->ui->tableHosts->selectedItems())
        selected.append(item->data(Qt::UserRole).toString());

    {
        QSignalBlocker blocker(this->ui->tableHosts);
        this->ui->tableHosts->clearSelection();
        this->ui->tableHosts->setRowCount(this->m_hosts.size());
        for (int i = 0; i < this->m_hosts.size(); ++i)
        {
            auto* nameItem = new QTableWidgetItem(this->m_hosts.at(i).name);
            nameItem->setData(Qt::UserRole, this->m_hosts.at(i).hostRef);
            this->ui->tableHosts->setItem(i, 0, nameItem);
            this->ui->tableHosts->setItem(i, 1, new QTableWidgetItem(powerOnModeFriendlyName(this->m_hosts.at(i).current)));
            if (selected.contains(this->m_hosts.at(i).hostRef))
            {
                this->ui->tableHosts->item(i, 0)->setSelected(true);
                this->ui->tableHosts->item(i, 1)->setSelected(true);
            }
        }
        if (this->ui->tableHosts->selectedItems().isEmpty())
            this->ui->tableHosts->selectRow(0);
        this->ui->tableHosts->resizeColumnToContents(0);
    }
    this->showSelectedMode();
}

QList<int> HostPowerONEditPage::selectedHosts() const
{
    QList<int> hosts;
    for (int i = 0; i < this->m_hosts.size(); ++i)
    {
        if (this->ui->hostsWidget->isHidden() || this->ui->tableHosts->item(i, 0)->isSelected())
            hosts.append(i);
    }
    return hosts;
}

void HostPowerONEditPage::showSelectedMode()
{
    const QList<int> hosts = this->selectedHosts();
    this->ui->groupBoxMode->setEnabled(!hosts.isEmpty());

    // Servers with different settings show none, and keep theirs until the user chooses one. C# disables them all at once
    this->m_currentMode = hosts.isEmpty() ? PowerOnMode() : this->m_hosts.at(hosts.first()).current;
    bool same = !hosts.isEmpty();
    for (int i : hosts)
    {
        const PowerOnMode& mode = this->m_hosts.at(i).current;
        same = same && !this->hasHostChanged(this->m_currentMode, mode) &&
               (!mode.password.isEmpty() || mode.passwordSecretUuid == this->m_currentMode.passwordSecretUuid);
    }
    if (!same)
        this->m_currentMode = PowerOnMode();

    this->m_programmaticUpdate = true;

    this->ui->textInterface->setText(this->m_currentMode.ipAddress);
    this->ui->textUser->setText(this->m_currentMode.username);
    this->ui->textPassword->setText(this->m_currentMode.password);
    this->ui->textCustomMode->setText(this->m_currentMode.customMode);
    this->ui->tableCustomParams->setRowCount(0);
    for (auto it = this->m_currentMode.customConfig.constBegin(); it != this->m_currentMode.customConfig.constEnd(); ++it)
        this->addCustomParam(it.key(), it.value());
    this->addCustomParam(QString(), QString()); // For a new one

    const QMap<PowerOnMode::Type, QAbstractButton*> buttons{
        {PowerOnMode::Disabled, this->ui->radioDisabled}, {PowerOnMode::WakeOnLAN, this->ui->radioWakeOnLAN},
        {PowerOnMode::iLO, this->ui->radioILO}, {PowerOnMode::DRAC, this->ui->radioDRAC}, {PowerOnMode::Custom, this->ui->radioCustom}};
    for (QAbstractButton* button : buttons)
    {
        // Otherwise the last one can't be unchecked
        button->setAutoExclusive(false);
        button->setChecked(same && button == buttons.value(this->m_currentMode.type));
        button->setAutoExclusive(true);
    }
    this->updateUIForMode(this->m_currentMode.type);

    this->m_programmaticUpdate = false;
}

void HostPowerONEditPage::addCustomParam(const QString& key, const QString& value)
{
    const QSignalBlocker blocker(this->ui->tableCustomParams);
    const int row = this->ui->tableCustomParams->rowCount();
    this->ui->tableCustomParams->insertRow(row);
    this->ui->tableCustomParams->setItem(row, 0, new QTableWidgetItem(key));
    this->ui->tableCustomParams->setItem(row, 1, new QTableWidgetItem(value));
}

void HostPowerONEditPage::applyMode()
{
    for (int i : this->selectedHosts())
    {
        this->m_hosts[i].current = this->m_currentMode;
        this->ui->tableHosts->item(i, 1)->setText(powerOnModeFriendlyName(this->m_currentMode));
    }
}

void HostPowerONEditPage::loadPasswords(int loadRequest)
{
    // C# LoadPowerOnMode: the page stays disabled while a worker thread reads the secrets, so
    // that settings can't be changed and saved without the password
    this->setEnabled(false);

    QStringList secretUuids;
    for (const HostMode& host : this->m_hosts)
    {
        if (!host.original.passwordSecretUuid.isEmpty())
            secretUuids.append(host.original.passwordSecretUuid);
    }
    const auto passwords = std::make_shared<QMap<QString, QString>>();
    auto* op = new DelegatedAsyncOperation(this->connection(), tr("Loading power on settings"), QString(), true,
                                           [secretUuids, passwords](DelegatedAsyncOperation* self)
    {
        for (const QString& uuid : secretUuids)
        {
            // The password stays empty if the secret can't be read
            try
            {
                const QString secretRef = XenAPI::Secret::get_by_uuid(self->GetSession(), uuid);
                if (!secretRef.isEmpty())
                    passwords->insert(uuid, XenAPI::Secret::get_value(self->GetSession(), secretRef));
            } catch (const std::exception&)
            {
            }
        }
    });

    const auto finish = [this, loadRequest, passwords]()
    {
        if (loadRequest != this->m_loadRequest)
            return;

        for (HostMode& host : this->m_hosts)
        {
            host.original.password = passwords->value(host.original.passwordSecretUuid);
            host.current.password = host.original.password;
        }
        this->showSelectedMode();

        this->setEnabled(true);
        this->m_loaded = true;
        emit this->populated();
    };
    connect(op, &AsyncOperation::completed, this, finish);
    connect(op, &AsyncOperation::failed, this, finish);
    op->RunAsync(true);
}

AsyncOperation* HostPowerONEditPage::SaveSettings()
{
    if (!this->HasChanged())
        return nullptr;
    
    QList<QPair<QString, PowerOnMode>> changedHosts;
    for (const HostMode& host : this->m_hosts)
    {
        if (this->hasHostChanged(host.original, host.current))
            changedHosts.append(qMakePair(host.hostRef, host.current));
    }
    
    return new SavePowerOnSettingsAction(this->connection(), changedHosts, true, this);
}

bool HostPowerONEditPage::HasChanged() const
{
    if (!this->m_loaded)
        return false;
    
    return std::any_of(this->m_hosts.cbegin(), this->m_hosts.cend(), [this](const HostMode& host) { return this->hasHostChanged(host.original, host.current); });
}

bool HostPowerONEditPage::hasHostChanged(const PowerOnMode& originalMode, const PowerOnMode& currentMode) const
{
    if (originalMode.type != currentMode.type)
        return true;
    
    if (powerOnModeToString(originalMode) != powerOnModeToString(currentMode))
        return true;
    
    if (currentMode.type == PowerOnMode::iLO || currentMode.type == PowerOnMode::DRAC)
    {
        if (originalMode.ipAddress != currentMode.ipAddress ||
            originalMode.username != currentMode.username ||
            originalMode.password != currentMode.password)
            return true;
    }
    
    if (currentMode.type == PowerOnMode::Custom)
    {
        if (originalMode.customConfig != currentMode.customConfig)
            return true;
    }
    
    return false;
}

bool HostPowerONEditPage::IsValidToSave() const
{
    if (!this->m_loaded)
        return true;
    
    // On macOS a click on OK doesn't take the focus, so what is being typed into the table isn't in it yet
    QWidget* editor = QApplication::focusWidget();
    if (editor && this->ui->tableCustomParams->isAncestorOf(editor))
        this->ui->tableCustomParams->setFocus();

    // Reset validation state
    HostPowerONEditPage* self = const_cast<HostPowerONEditPage*>(this);
    self->m_validationMessage.clear();
    self->m_validationWidget = nullptr;
    self->m_validationHost = -1;

    for (int i = 0; i < this->m_hosts.size(); ++i)
    {
        const PowerOnMode& mode = this->m_hosts.at(i).current;
        // Matches C# StringUtility.IsIPAddress() check
        if ((mode.type == PowerOnMode::iLO || mode.type == PowerOnMode::DRAC) && QHostAddress(mode.ipAddress).isNull())
        {
            self->m_validationMessage = tr("Invalid IP address");
            self->m_validationWidget = this->ui->textInterface;
        } else if (mode.type == PowerOnMode::Custom && mode.customMode.trimmed().isEmpty())
        {
            self->m_validationMessage = tr("Please specify a custom power-on mode");
            self->m_validationWidget = this->ui->textCustomMode;
        } else
        {
            continue;
        }

        self->m_validationHost = i;
        if (this->m_hosts.size() > 1)
            self->m_validationMessage.prepend(this->m_hosts.at(i).name + ": ");
        return false;
    }

    return true;
}

void HostPowerONEditPage::Cleanup()
{
    // Nothing to cleanup
}

void HostPowerONEditPage::onRadioDisabledToggled(bool checked)
{
    if (!checked)
        return;
    
    this->updateUIForMode(PowerOnMode::Disabled);
    
    if (this->m_programmaticUpdate)
        return;
    
    this->m_currentMode.type = PowerOnMode::Disabled;
    this->applyMode();
}

void HostPowerONEditPage::onRadioWakeOnLANToggled(bool checked)
{
    if (!checked)
        return;
    
    this->updateUIForMode(PowerOnMode::WakeOnLAN);
    
    if (this->m_programmaticUpdate)
        return;
    
    this->m_currentMode.type = PowerOnMode::WakeOnLAN;
    this->applyMode();
}

void HostPowerONEditPage::onRadioILOToggled(bool checked)
{
    if (!checked)
        return;
    
    this->updateUIForMode(PowerOnMode::iLO);
    
    if (this->m_programmaticUpdate)
        return;
    
    this->m_currentMode.type = PowerOnMode::iLO;
    this->updateModeFromCredentials();
}

void HostPowerONEditPage::onRadioDRACToggled(bool checked)
{
    if (!checked)
        return;
    
    this->updateUIForMode(PowerOnMode::DRAC);
    
    if (this->m_programmaticUpdate)
        return;
    
    this->m_currentMode.type = PowerOnMode::DRAC;
    this->updateModeFromCredentials();
}

void HostPowerONEditPage::onRadioCustomToggled(bool checked)
{
    if (!checked)
        return;
    
    this->updateUIForMode(PowerOnMode::Custom);
    
    if (this->m_programmaticUpdate)
        return;
    
    this->m_currentMode.type = PowerOnMode::Custom;
    this->updateModeFromCustom();
}

void HostPowerONEditPage::onTextInterfaceChanged(const QString& text)
{
    Q_UNUSED(text);
    if (!this->m_programmaticUpdate)
        this->updateModeFromCredentials();
}

void HostPowerONEditPage::onTextUserChanged(const QString& text)
{
    Q_UNUSED(text);
    if (!this->m_programmaticUpdate)
        this->updateModeFromCredentials();
}

void HostPowerONEditPage::onTextPasswordChanged(const QString& text)
{
    Q_UNUSED(text);
    if (!this->m_programmaticUpdate)
        this->updateModeFromCredentials();
}

void HostPowerONEditPage::onTextCustomModeChanged(const QString& text)
{
    Q_UNUSED(text);
    if (!this->m_programmaticUpdate)
        this->updateModeFromCustom();
}

void HostPowerONEditPage::onCustomParamsCellChanged(int row, int column)
{
    if (this->m_programmaticUpdate)
        return;

    this->updateModeFromCustom();
    if (row == this->ui->tableCustomParams->rowCount() - 1 && !this->ui->tableCustomParams->item(row, column)->text().isEmpty())
        this->addCustomParam(QString(), QString());
}

void HostPowerONEditPage::updateModeFromCredentials()
{
    if (this->m_currentMode.type == PowerOnMode::iLO || this->m_currentMode.type == PowerOnMode::DRAC) {
        this->m_currentMode.ipAddress = this->ui->textInterface->text();
        this->m_currentMode.username = this->ui->textUser->text();
        const QString newPassword = this->ui->textPassword->text();
        if (!newPassword.isEmpty())
        {
            this->m_currentMode.password = newPassword;
            this->m_currentMode.passwordSecretUuid.clear();
        }
        this->applyMode();
    }
}

void HostPowerONEditPage::updateModeFromCustom()
{
    if (this->m_currentMode.type == PowerOnMode::Custom)
    {
        this->m_currentMode.customMode = this->ui->textCustomMode->text();
        
        // Update custom config from table
        this->m_currentMode.customConfig.clear();
        this->m_currentMode.passwordSecretUuid.clear();
        for (int row = 0; row < this->ui->tableCustomParams->rowCount(); ++row)
        {
            QTableWidgetItem* keyItem = this->ui->tableCustomParams->item(row, 0);
            QTableWidgetItem* valueItem = this->ui->tableCustomParams->item(row, 1);
            
            if (keyItem && valueItem)
            {
                QString key = keyItem->text().trimmed();
                QString value = valueItem->text().trimmed();
                
                if (!key.isEmpty() && !value.isEmpty())
                {
                    this->m_currentMode.customConfig[key] = value;
                    if (key == "power_on_password_secret")
                        this->m_currentMode.passwordSecretUuid = value;
                }
            }
        }
        this->applyMode();
    }
}

void HostPowerONEditPage::updateUIForMode(PowerOnMode::Type type)
{
    switch (type)
    {
        case PowerOnMode::Disabled:
        case PowerOnMode::WakeOnLAN:
            this->ui->groupBoxCredentials->setVisible(false);
            this->ui->textCustomMode->setVisible(false);
            break;
        case PowerOnMode::iLO:
        case PowerOnMode::DRAC:
            this->ui->groupBoxCredentials->setVisible(true);
            this->ui->credentialsWidget->setVisible(true);
            this->ui->tableCustomParams->setVisible(false);
            this->ui->textCustomMode->setVisible(false);
            break;
        case PowerOnMode::Custom:
            this->ui->groupBoxCredentials->setVisible(true);
            this->ui->credentialsWidget->setVisible(false);
            this->ui->tableCustomParams->setVisible(true);
            this->ui->textCustomMode->setVisible(true);
            break;
    }
}

void HostPowerONEditPage::ShowLocalValidationMessages()
{
    // Show validation errors as tooltip near the invalid widget
    // Matches C# HelpersGUI.ShowBalloonMessage(ctrl, _invalidParamToolTip)
    if (this->m_validationWidget && !this->m_validationMessage.isEmpty())
    {
        if (!this->ui->hostsWidget->isHidden())
            this->ui->tableHosts->selectRow(this->m_validationHost);
        QToolTip::showText(
            this->m_validationWidget->mapToGlobal(QPoint(0, this->m_validationWidget->height())),
            this->m_validationMessage,
            this->m_validationWidget
        );
        
        // Optionally set focus to the invalid field
        this->m_validationWidget->setFocus();
    }
}

void HostPowerONEditPage::HideLocalValidationMessages()
{
    // Hide tooltip
    // Matches C# _invalidParamToolTip.Hide(ctrl)
    if (this->m_validationWidget)
    {
        QToolTip::hideText();
    }
}
