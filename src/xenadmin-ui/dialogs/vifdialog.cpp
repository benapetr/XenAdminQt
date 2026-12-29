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

#include "vifdialog.h"
#include "ui_vifdialog.h"
#include "warningdialogs/warningdialog.h"
#include "xen/network/connectionsmanager.h"
#include "xen/network/connection.h"
#include "xen/vm.h"
#include "xen/vif.h"
#include "xen/network.h"
#include "xencache.h"
#include "settingsmanager.h"
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QDebug>

VIFDialog::VIFDialog(QSharedPointer<VM> vm, int deviceId, QWidget* parent)
    : QDialog(parent),
      ui(new Ui::VIFDialog),
      m_connection(vm ? vm->GetConnection() : nullptr),
      m_vm(vm),
      m_vmRef(vm ? vm->OpaqueRef() : QString()),
      m_deviceId(deviceId),
      m_isEditMode(false),
      m_allowSriov(vm && vm->HasSriovRecommendation())
{
    this->ui->setupUi(this);
    this->setWindowTitle(this->tr("Add Network Interface"));

    // Connect signals
    connect(this->ui->comboBoxNetwork, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &VIFDialog::onNetworkChanged);
    connect(this->ui->radioButtonAutogenerate, &QRadioButton::toggled, this, &VIFDialog::onMACRadioChanged);
    connect(this->ui->radioButtonManual, &QRadioButton::toggled, this, &VIFDialog::onMACRadioChanged);
    connect(this->ui->lineEditMAC, &QLineEdit::textChanged, this, &VIFDialog::onMACTextChanged);
    connect(this->ui->checkBoxQoS, &QCheckBox::toggled, this, &VIFDialog::onQoSCheckboxChanged);
    connect(this->ui->spinBoxQoS, QOverload<int>::of(&QSpinBox::valueChanged), this, &VIFDialog::onQoSValueChanged);
}

VIFDialog::VIFDialog(XenConnection* connection, int deviceId, bool allowSriov, QWidget* parent)
    : QDialog(parent),
      ui(new Ui::VIFDialog),
      m_connection(connection),
      m_deviceId(deviceId),
      m_isEditMode(false),
      m_allowSriov(allowSriov)
{
    this->ui->setupUi(this);
    this->setWindowTitle(this->tr("Add Network Interface"));

    // Connect signals
    connect(this->ui->comboBoxNetwork, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &VIFDialog::onNetworkChanged);
    connect(this->ui->radioButtonAutogenerate, &QRadioButton::toggled, this, &VIFDialog::onMACRadioChanged);
    connect(this->ui->radioButtonManual, &QRadioButton::toggled, this, &VIFDialog::onMACRadioChanged);
    connect(this->ui->lineEditMAC, &QLineEdit::textChanged, this, &VIFDialog::onMACTextChanged);
    connect(this->ui->checkBoxQoS, &QCheckBox::toggled, this, &VIFDialog::onQoSCheckboxChanged);
    connect(this->ui->spinBoxQoS, QOverload<int>::of(&QSpinBox::valueChanged), this, &VIFDialog::onQoSValueChanged);
}

VIFDialog::VIFDialog(QSharedPointer<VIF> vif, QWidget* parent)
    : QDialog(parent),
      ui(new Ui::VIFDialog),
      m_connection(vif ? vif->GetConnection() : nullptr),
      m_vm(vif ? vif->GetVM() : QSharedPointer<VM>()),
      m_vif(vif),
      m_deviceId(0),
      m_isEditMode(true),
      m_allowSriov(m_vm && m_vm->HasSriovRecommendation())
{
    this->ui->setupUi(this);
    this->setWindowTitle(tr("Virtual Interface Properties"));

    // Get existing VIF data
    if (this->m_vif && this->m_vif->IsValid())
    {
        this->m_existingVif["network"] = this->m_vif->GetNetworkRef();
        this->m_existingVif["MAC"] = this->m_vif->GetMAC();
        this->m_existingVif["device"] = this->m_vif->GetDevice();
        this->m_existingVif["qos_algorithm_type"] = this->m_vif->QosAlgorithmType();
        this->m_existingVif["qos_algorithm_params"] = this->m_vif->QosAlgorithmParams();
        this->m_existingVif["VM"] = this->m_vif->GetVMRef();

        // The VIF is destroyed and created again, so whatever is missing here is lost (C# newVif.UpdateFrom(ExistingVif))
        const QVariantMap data = this->m_vif->GetData();
        for (const char* key : {"other_config", "locking_mode", "ipv4_allowed", "ipv6_allowed"})
        {
            if (data.contains(key))
                this->m_existingVif[key] = data.value(key);
        }
        this->m_vmRef = this->m_vif->GetVMRef();
        this->m_deviceId = this->m_vif->GetDevice().toInt();
    }

    // Connect signals
    connect(this->ui->comboBoxNetwork, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &VIFDialog::onNetworkChanged);
    connect(this->ui->radioButtonAutogenerate, &QRadioButton::toggled, this, &VIFDialog::onMACRadioChanged);
    connect(this->ui->radioButtonManual, &QRadioButton::toggled, this, &VIFDialog::onMACRadioChanged);
    connect(this->ui->lineEditMAC, &QLineEdit::textChanged, this, &VIFDialog::onMACTextChanged);
    connect(this->ui->checkBoxQoS, &QCheckBox::toggled, this, &VIFDialog::onQoSCheckboxChanged);
    connect(this->ui->spinBoxQoS, QOverload<int>::of(&QSpinBox::valueChanged), this, &VIFDialog::onQoSValueChanged);
}

VIFDialog::VIFDialog(XenConnection* connection, const QVariantMap& existingVif, int deviceId, bool allowSriov, QWidget* parent)
    : QDialog(parent),
      ui(new Ui::VIFDialog),
      m_connection(connection),
      m_deviceId(deviceId),
      m_existingVif(existingVif),
      m_isEditMode(true),
      m_allowSriov(allowSriov)
{
    this->ui->setupUi(this);
    this->setWindowTitle(tr("Virtual Interface Properties"));

    if (this->m_existingVif.contains("VM"))
        this->m_vmRef = this->m_existingVif.value("VM").toString();

    // Connect signals
    connect(this->ui->comboBoxNetwork, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &VIFDialog::onNetworkChanged);
    connect(this->ui->radioButtonAutogenerate, &QRadioButton::toggled, this, &VIFDialog::onMACRadioChanged);
    connect(this->ui->radioButtonManual, &QRadioButton::toggled, this, &VIFDialog::onMACRadioChanged);
    connect(this->ui->lineEditMAC, &QLineEdit::textChanged, this, &VIFDialog::onMACTextChanged);
    connect(this->ui->checkBoxQoS, &QCheckBox::toggled, this, &VIFDialog::onQoSCheckboxChanged);
    connect(this->ui->spinBoxQoS, QOverload<int>::of(&QSpinBox::valueChanged), this, &VIFDialog::onQoSValueChanged);
}

VIFDialog::~VIFDialog()
{
    delete this->ui;
}

void VIFDialog::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);
    this->loadNetworks();
    this->loadVifDetails();
    this->validateInput();
}

void VIFDialog::loadNetworks()
{
    // C#: LoadNetworks() - loads all networks and filters them
    this->ui->comboBoxNetwork->clear();

    if (!this->m_connection || !this->m_connection->GetCache())
        return;

    const bool showHidden = SettingsManager::instance().GetShowHiddenObjects();
    const QString currentNetworkRef = this->m_existingVif.value("network").toString();
    QList<QPair<QString, QString>> networks; // <ref, name>
    QList<QSharedPointer<Network>> allNetworks = this->m_connection->GetCache()->GetAll<Network>();
    for (const QSharedPointer<Network>& network : allNetworks)
    {
        if (!network || !network->IsValid())
            continue;

        // The network that the VIF is on already stays in the list, or another one would be chosen without the user's doing
        if (network->OpaqueRef() != currentNetworkRef
            && (!network->Show(showHidden) || network->IsMember() || (network->IsSriov() && !this->m_allowSriov)))
            continue;

        networks.append(qMakePair(network->OpaqueRef(), network->GetName()));
    }

    // Sort by name
    std::sort(networks.begin(), networks.end(),
              [](const QPair<QString, QString>& a, const QPair<QString, QString>& b) {
                  return a.second < b.second;
              });

    // Add to combobox
    for (const auto& network : networks)
    {
        this->ui->comboBoxNetwork->addItem(network.second, network.first);
    }

    if (this->ui->comboBoxNetwork->count() == 0)
    {
        this->ui->comboBoxNetwork->addItem(this->tr("<None>"), QString());
    }

    this->ui->comboBoxNetwork->setCurrentIndex(0);
}

void VIFDialog::loadVifDetails()
{
    // C#: LoadDetails() - loads VIF settings if editing

    if (!this->m_isEditMode || this->m_existingVif.isEmpty())
    {
        // New VIF - use defaults
        this->ui->radioButtonAutogenerate->setChecked(true);
        this->ui->checkBoxQoS->setChecked(false);
        return;
    }

    // Editing existing VIF - load its settings

    // Select the network
    QString networkRef = this->m_existingVif.value("network").toString();
    int networkIndex = this->ui->comboBoxNetwork->findData(networkRef);
    if (networkIndex >= 0)
        this->ui->comboBoxNetwork->setCurrentIndex(networkIndex);

    // Load MAC address
    QString mac = this->m_existingVif.value("MAC").toString();
    if (!mac.isEmpty())
    {
        this->ui->radioButtonManual->setChecked(true);
        this->ui->lineEditMAC->setText(mac);
    } else
    {
        this->ui->radioButtonAutogenerate->setChecked(true);
    }

    // Load QoS settings
    QString qosAlgorithm = this->m_existingVif.value("qos_algorithm_type").toString();
    if (qosAlgorithm == "ratelimit")
    {
        this->ui->checkBoxQoS->setChecked(true);

        QVariantMap qosParams = this->m_existingVif.value("qos_algorithm_params").toMap();
        if (qosParams.contains("kbps"))
        {
            int kbps = qosParams.value("kbps").toInt();
            this->ui->spinBoxQoS->setValue(kbps);
        }
    } else
    {
        this->ui->checkBoxQoS->setChecked(false);
    }
}

QVariantMap VIFDialog::getVifSettings() const
{
    // C#: GetNewSettings() or NewVif() - returns VIF record

    QVariantMap vif;

    // Copy existing VIF data if editing
    if (this->m_isEditMode && !this->m_existingVif.isEmpty())
    {
        vif = this->m_existingVif;
    }

    // Set/update fields
    vif["network"] = this->getSelectedNetworkRef();
    vif["MAC"] = this->getSelectedMAC();
    vif["device"] = QString::number(this->m_deviceId);
    vif["VM"] = this->m_vm ? this->m_vm->OpaqueRef() : this->m_vmRef;

    // Set MTU from the network (XenServer requires this field)
    // C# Network class has default MTU of 1500 (Network.cs line 875)
    QString networkRef = this->getSelectedNetworkRef();
    if (!networkRef.isEmpty() && this->m_connection && this->m_connection->GetCache())
    {
        QSharedPointer<Network> network = this->m_connection->GetCache()->ResolveObject<Network>(networkRef);
        vif["MTU"] = network ? network->GetMTU() : 1500;
    } else
    {
        vif["MTU"] = 1500; // Default MTU
    }

    // Required by XenServer API, a new VIF has an empty one
    // C# VIF class has default: new Dictionary<string, string>() {} (VIF.cs line 1241)
    if (!vif.contains("other_config"))
        vif["other_config"] = QVariantMap();

    // QoS settings - MUST set both qos_algorithm_type and qos_algorithm_params
    // C# VIFDialog.cs NewVif() method (lines 209-223)
    if (this->ui->checkBoxQoS->isChecked())
    {
        vif["qos_algorithm_type"] = "ratelimit";

        QVariantMap qosParams;
        qosParams["kbps"] = QString::number(this->ui->spinBoxQoS->value());
        vif["qos_algorithm_params"] = qosParams;
    } else
    {
        // Always set qos_algorithm_type to empty string when QoS disabled
        // C# VIF class default: private string _qos_algorithm_type = ""; (VIF.cs line 1337)
        vif["qos_algorithm_type"] = "";

        // Preserve the params even if QoS is disabled (C# behavior)
        if (this->ui->spinBoxQoS->value() > 0)
        {
            QVariantMap qosParams;
            qosParams["kbps"] = QString::number(this->ui->spinBoxQoS->value());
            vif["qos_algorithm_params"] = qosParams;
        } else
        {
            // Set empty params map if no value (C# VIF class default)
            vif["qos_algorithm_params"] = QVariantMap();
        }
    }

    return vif;
}

bool VIFDialog::hasChanges() const
{
    // C#: ChangesHaveBeenMade property

    if (!this->m_isEditMode)
        return true;

    if (this->m_existingVif.isEmpty())
        return true;

    // Check network
    if (this->m_existingVif.value("network").toString() != this->getSelectedNetworkRef())
        return true;

    // Check MAC
    if (this->m_existingVif.value("MAC").toString() != this->getSelectedMAC())
        return true;

    // Check device
    if (this->m_existingVif.value("device").toInt() != this->m_deviceId)
        return true;

    // Check QoS
    QString existingQoS = this->m_existingVif.value("qos_algorithm_type").toString();
    if (existingQoS == "ratelimit")
    {
        if (!this->ui->checkBoxQoS->isChecked())
            return true;

        QVariantMap existingParams = this->m_existingVif.value("qos_algorithm_params").toMap();
        QString existingKbps = existingParams.value("kbps").toString();
        QString currentKbps = QString::number(this->ui->spinBoxQoS->value());

        if (existingKbps != currentKbps)
            return true;
    } else if (existingQoS.isEmpty())
    {
        if (this->ui->checkBoxQoS->isChecked())
            return true;
    }

    return false;
}

QString VIFDialog::getSelectedNetworkRef() const
{
    int index = this->ui->comboBoxNetwork->currentIndex();
    if (index < 0)
        return QString();

    return this->ui->comboBoxNetwork->itemData(index).toString();
}

QString VIFDialog::getSelectedMAC() const
{
    // C#: SelectedMac property
    if (this->ui->radioButtonAutogenerate->isChecked())
        return QString(); // Empty string means autogenerate

    return this->ui->lineEditMAC->text();
}

bool VIFDialog::isValidNetwork(QString* error) const
{
    // C#: IsValidNetwork()
    QString networkRef = this->getSelectedNetworkRef();

    if (networkRef.isEmpty())
    {
        if (error)
            *error = this->tr("Please select a network");
        return false;
    }

    return true;
}

bool VIFDialog::isValidMAC(QString* error) const
{
    // C#: IsValidMAc()

    if (this->ui->radioButtonAutogenerate->isChecked())
        return true;

    QString mac = this->ui->lineEditMAC->text().trimmed();

    if (mac.isEmpty())
    {
        if (error)
            *error = this->tr("Please enter a MAC address or select autogenerate");
        return false;
    }

    // Validate MAC address format: aa:bb:cc:dd:ee:ff or aabbccddeeff
    // C#: Helpers.IsValidMAC()
    QRegularExpression macRegex("^([0-9A-Fa-f]{2}[:-]){5}([0-9A-Fa-f]{2})$|^([0-9A-Fa-f]{12})$");
    if (!macRegex.match(mac).hasMatch())
    {
        if (error)
            *error = this->tr("Invalid MAC address format. Use format: aa:bb:cc:dd:ee:ff");
        return false;
    }

    return true;
}

bool VIFDialog::isValidQoS(QString* error) const
{
    // C#: IsValidQoSLimit()

    if (!this->ui->checkBoxQoS->isChecked())
        return true;

    int value = this->ui->spinBoxQoS->value();
    if (value <= 0)
    {
        if (error)
            *error = this->tr("Please enter a valid QoS limit (must be greater than 0)");
        return false;
    }

    return true;
}

QSharedPointer<VM> VIFDialog::findVMWithMAC(const QString& mac) const
{
    const auto normalized = [](const QString& address) { return address.toLower().remove(':').remove('-'); };
    const QString wanted = normalized(mac);

    for (XenConnection* connection : Xen::ConnectionsManager::instance()->GetConnectedConnections())
    {
        for (const QSharedPointer<VIF>& vif : connection->GetCache()->GetAll<VIF>())
        {
            // Skip the VIF we're editing
            if (!vif || (this->m_vif && connection == this->m_connection && vif->OpaqueRef() == this->m_vif->OpaqueRef()))
                continue;

            if (normalized(vif->GetMAC()) != wanted)
                continue;

            const QSharedPointer<VM> vm = vif->GetVM();
            if (vm && vm->IsRealVM())
                return vm;
        }
    }

    return QSharedPointer<VM>();
}

void VIFDialog::accept()
{
    // C#: VIFDialog_FormClosing. An address that was there before is not the user's choice of now.
    const QString mac = this->getSelectedMAC();
    if (!mac.isEmpty() && mac != this->m_existingVif.value("MAC").toString())
    {
        const QSharedPointer<VM> vm = this->findVMWithMAC(mac);
        if (vm && WarningDialog::ShowYesNo(tr("The MAC address entered has already been assigned to the VM:\n%1\n\nAre you sure you want to continue?")
                                               .arg(vm->GetNameWithLocation()),
                                           tr("Duplicate MAC address"), this) != WarningDialog::Result::Yes)
            return;
    }

    QDialog::accept();
}

void VIFDialog::validateInput()
{
    // C#: ValidateInput()

    QString error;
    bool valid = true;

    if (!this->isValidNetwork(&error))
    {
        valid = false;
    } else if (!this->isValidMAC(&error))
    {
        valid = false;
    } else if (!this->isValidQoS(&error))
    {
        valid = false;
    }

    // Update OK button and error display
    this->ui->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(valid);

    if (!valid && !error.isEmpty())
    {
        this->ui->errorWidget->setVisible(true);
        this->ui->labelError->setText(error);
    } else
    {
        this->ui->errorWidget->setVisible(false);
    }
}

void VIFDialog::onNetworkChanged()
{
    this->validateInput();
}

void VIFDialog::onMACRadioChanged()
{
    // Enable/disable MAC text field based on radio selection
    bool manualMode = this->ui->radioButtonManual->isChecked();
    this->ui->lineEditMAC->setEnabled(manualMode);

    if (manualMode)
        this->ui->lineEditMAC->setFocus();

    this->validateInput();
}

void VIFDialog::onMACTextChanged()
{
    // Auto-select manual radio when typing
    if (!this->ui->lineEditMAC->text().isEmpty())
        this->ui->radioButtonManual->setChecked(true);

    this->validateInput();
}

void VIFDialog::onQoSCheckboxChanged()
{
    // Enable/disable QoS fields based on checkbox
    bool enabled = this->ui->checkBoxQoS->isChecked();
    this->ui->labelQoS->setEnabled(enabled);
    this->ui->spinBoxQoS->setEnabled(enabled);

    this->validateInput();
}

void VIFDialog::onQoSValueChanged()
{
    // Auto-check QoS checkbox when changing value
    if (this->ui->spinBoxQoS->value() > 0 && !this->ui->checkBoxQoS->isChecked())
        this->ui->checkBoxQoS->setChecked(true);

    this->validateInput();
}
