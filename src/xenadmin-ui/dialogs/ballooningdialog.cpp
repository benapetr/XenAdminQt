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

#include <QMessageBox>
#include <QDebug>
#include <QDomDocument>
#include <QSignalBlocker>
#include <QComboBox>
#include "globals.h"
#include "ballooningdialog.h"
#include "ui_ballooningdialog.h"
#include "xen/network/connection.h"
#include "xen/host.h"
#include "xen/hostmetrics.h"
#include "xen/vm.h"
#include "xen/vmmetrics.h"
#include "xencache.h"
#include "actionprogressdialog.h"
#include "xen/actions/vm/changememorysettingsaction.h"
#include "operations/multipleaction.h"
#include <algorithm>
#include <limits>

BallooningDialog::BallooningDialog(const QSharedPointer<VM> &vm, QWidget* parent) : QDialog(parent),
      ui(new Ui::BallooningDialog),
      m_maxDynMin(-1.0),
      m_memorySpinnerMax(0)
{
    this->ui->setupUi(this);

    this->m_vm = vm;
    this->m_vms = {vm};

    if (!this->m_vm || !this->m_vm->IsValid())
    {
        QMessageBox::critical(this, tr("Error"), tr("Failed to load VM data"));
        return;
    }

    this->m_connection = vm->GetConnection();

    // Store original memory settings
    this->m_originalStaticMin = this->m_vm->GetMemoryStaticMin();
    this->m_originalStaticMax = this->m_vm->GetMemoryStaticMax();
    this->m_originalDynamicMin = this->m_vm->GetMemoryDynamicMin();
    this->m_originalDynamicMax = this->m_vm->GetMemoryDynamicMax();

    this->m_isTemplate = this->m_vm->IsTemplate();

    // Check if VM supports ballooning (DMC)
    // C# Reference: BallooningDialog.cs line 52 - vm.UsesBallooning()
    this->m_hasBallooning = vm->SupportsBallooning();
    this->m_memorySpinnerMax = this->getMemorySpinnerMax();

    // Connect signals
    connect(this->ui->radioFixed, &QRadioButton::toggled, this, &BallooningDialog::onFixedRadioToggled);
    connect(this->ui->radioDynamic, &QRadioButton::toggled, this, &BallooningDialog::onDynamicRadioToggled);
    connect(this->ui->spinnerFixed, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &BallooningDialog::onFixedValueChanged);
    connect(this->ui->spinnerDynMin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &BallooningDialog::onDynMinValueChanged);
    connect(this->ui->spinnerDynMax, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &BallooningDialog::onDynMaxValueChanged);
    connect(this->ui->vmShinyBar, &VMShinyBar::sliderDragged, this, &BallooningDialog::onShinyBarSliderDragged);
    connect(this->ui->checkBoxAdvanced, &QCheckBox::toggled, this, &BallooningDialog::onAdvancedToggled);
    connect(this->ui->spinnerStaticMax, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &BallooningDialog::onStaticMaxValueChanged);
    connect(this->ui->spinnerStaticMin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &BallooningDialog::onStaticMinValueChanged);
    connect(this->ui->comboUnits, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &BallooningDialog::onUnitsChanged);
    connect(this->ui->buttonBox, &QDialogButtonBox::accepted, this, &BallooningDialog::onAccepted);

    // Populate controls with current values
    this->populateControls();
    this->updateDMCAvailability();
}

BallooningDialog::BallooningDialog(const QList<QSharedPointer<VM>>& vms, QWidget* parent)
    : BallooningDialog(vms.isEmpty() ? QSharedPointer<VM>() : vms.first(), parent)
{
    this->m_vms = vms;
    if (!vms.isEmpty())
    {
        this->ui->labelRubric->setText(tr("Configure the memory allocation for each of the %1 selected VMs.").arg(vms.size()));
        this->m_memorySpinnerMax = this->getMemorySpinnerMax();
        this->populateControls();
        this->updateDMCAvailability();
    }
}

void BallooningDialog::SetEmbedded()
{
    this->setWindowFlags(Qt::Widget);
    this->ui->buttonBox->hide();
}

bool BallooningDialog::ApplyChanges()
{
    this->ui->spinnerFixed->interpretText();
    this->ui->spinnerDynMin->interpretText();
    this->ui->spinnerDynMax->interpretText();
    this->ui->spinnerStaticMin->interpretText();
    this->ui->spinnerStaticMax->interpretText();
    return this->applyMemoryChanges();
}

BallooningDialog::~BallooningDialog()
{
    delete this->ui;
}

void BallooningDialog::populateControls()
{
    // C# Reference: VMMemoryControlsBasic.cs Populate() method

    const QSignalBlocker fixedRadioBlocker(this->ui->radioFixed);
    const QSignalBlocker dynamicRadioBlocker(this->ui->radioDynamic);
    const QSignalBlocker advancedBlocker(this->ui->checkBoxAdvanced);

    // Set rubric text based on template status
    if (this->m_isTemplate)
    {
        this->ui->labelRubric->setText(tr("Specify memory allocation for this template. Dynamic Memory Control allows you to specify a minimum and maximum memory value."));
    }

    const qint64 staticMaxMB = this->m_originalStaticMax / BINARY_MEGA;

    // If the VM has > 2GB of RAM, select GB as default
    this->m_memoryUnit = staticMaxMB <= 2048 ? MemorySpinner::Unit::MB : MemorySpinner::Unit::GB;
    {
        QSignalBlocker blockUnits(this->ui->comboUnits);
        this->ui->comboUnits->setCurrentIndex(this->m_memoryUnit == MemorySpinner::Unit::GB ? 1 : 0);
    }
    this->applyUnitToSpinners();

    // Set spinner values
    this->ui->spinnerFixed->SetValueInBytes(this->m_originalStaticMax);
    this->ui->spinnerDynMin->SetValueInBytes(this->m_originalDynamicMin);
    this->ui->spinnerDynMax->SetValueInBytes(this->m_originalDynamicMax);
    this->ui->spinnerStaticMin->SetValueInBytes(this->m_originalStaticMin);
    this->ui->spinnerStaticMax->SetValueInBytes(this->m_originalStaticMax);
    this->ui->advancedWidget->setVisible(false);
    this->ui->checkBoxAdvanced->setChecked(this->vmUsesBallooning());
    this->ui->advancedWidget->setVisible(this->ui->checkBoxAdvanced->isChecked());

    // Set initial radio button state
    // C# Reference: VMMemoryControlsBasic.cs line 63-68
    if (this->m_hasBallooning && this->m_originalDynamicMin != this->m_originalStaticMax)
    {
        this->ui->radioDynamic->setChecked(true);
    } else
    {
        this->ui->radioFixed->setChecked(true);
    }

    if (this->m_vm)
        this->ui->vmShinyBar->Populate(this->m_vms, true);

    //QString powerState = this->m_vm ? this->m_vm->GetPowerState() : QString();
    //bool vmRunning = powerState != "Halted";
    this->ui->checkBoxDeferReboot->setVisible(false);

    // This feature doesn't work due to lack of support from xapi side
    /*
    this->checkboxDeferVisible = vmRunning;
    if (!vmRunning)
        this->ui->checkBoxDeferReboot->setChecked(false);
    */

    this->setSpinnerEnabled(this->ui->radioFixed->isChecked(), this->ui->radioDynamic->isChecked());
    this->setIncrements();
    this->updateSpinnerRanges();
    this->updateShinyBar();
}

void BallooningDialog::updateDMCAvailability()
{
    // C# Reference: VMMemoryControlsBasic.cs Populate() line 59-149

    // Check if DMC (Dynamic Memory Control) is available
    bool dmcAvailable = this->m_hasBallooning;

    // Disable dynamic radio if DMC not supported
    if (!dmcAvailable)
    {
        this->ui->radioDynamic->setEnabled(false);
        this->ui->dynamicDetailsWidget->setEnabled(false);

        QString reason;
        if (this->m_isTemplate)
        {
            reason = tr("Dynamic Memory Control is not available for templates.");
        } else
        {
            // Check virtualization status from VM data
            // This is simplified - C# does more detailed checking
            QString powerState = this->m_vm->GetPowerState();
            if (powerState == "Halted")
            {
                reason = tr("Dynamic Memory Control requires the VM to have Xen VM Tools installed. "
                            "Start the VM and install the tools to enable this feature.");
            } else
            {
                reason = tr("Dynamic Memory Control is not available for this VM.");
            }
        }

        this->ui->labelDMCUnavailable->setText(reason);
        this->ui->labelDMCUnavailable->setVisible(true);
    } else
    {
        this->ui->dynamicDetailsWidget->setEnabled(true);
        this->ui->labelDMCUnavailable->setVisible(false);
    }
}

void BallooningDialog::updateSpinnerRanges()
{
    // C# Reference: VMMemoryControlsBasic.cs SetSpinnerRanges()

    // Set minimum allowed values (e.g., 128 MB)
    const qint64 minMemoryBytes = 128 * BINARY_MEGA;

    QSignalBlocker blockFixed(this->ui->spinnerFixed);
    QSignalBlocker blockDynMin(this->ui->spinnerDynMin);
    QSignalBlocker blockDynMax(this->ui->spinnerDynMax);
    QSignalBlocker blockStaticMin(this->ui->spinnerStaticMin);
    QSignalBlocker blockStaticMax(this->ui->spinnerStaticMax);
    this->ui->spinnerStaticMax->SetRangeInBytes(128 * BINARY_MEGA, this->m_memorySpinnerMax);

    // Get maximum allowed from VM or use reasonable default
    qint64 maxMemoryBytes = this->m_memorySpinnerMax > 0 ? this->m_memorySpinnerMax : this->m_originalStaticMax;

    // Update ranges for all spinners
    this->ui->spinnerFixed->SetRangeInBytes(minMemoryBytes, maxMemoryBytes);
    this->ui->spinnerDynMin->SetRangeInBytes(minMemoryBytes, maxMemoryBytes);
    this->ui->spinnerDynMax->SetRangeInBytes(minMemoryBytes, maxMemoryBytes);

    this->m_maxDynMin = this->calcMaxDynMin();

    qint64 staticMaxBytes = this->currentStaticMaxBytes();
    qint64 dynamicMinBytes = this->currentDynamicMinBytes();
    qint64 dynamicMaxBytes = this->currentDynamicMaxBytes();
    double ratio = this->getMemoryRatio();

    qint64 maxFixedBytes = maxMemoryBytes;
    if (this->m_maxDynMin >= 0 && static_cast<qint64>(this->m_maxDynMin) <= maxMemoryBytes)
        maxFixedBytes = static_cast<qint64>(this->m_maxDynMin);

    qint64 staticMinBytes = this->currentStaticMinBytes();
    qint64 minFixedBytes = staticMinBytes > minMemoryBytes ? staticMinBytes : minMemoryBytes;
    this->ui->spinnerFixed->SetRangeInBytes(minFixedBytes, maxFixedBytes);

    qint64 staticMinMaxBytes = staticMaxBytes;
    if (this->m_hasBallooning && this->ui->radioDynamic->isChecked())
    {
        if (dynamicMinBytes < staticMinMaxBytes)
            staticMinMaxBytes = dynamicMinBytes;
    }
    this->ui->spinnerStaticMin->SetRangeInBytes(qMin(minMemoryBytes, this->m_originalStaticMin), staticMinMaxBytes);
    if (this->currentStaticMinBytes() > staticMinMaxBytes)
        this->ui->spinnerStaticMin->SetValueInBytes(staticMinMaxBytes);

    if (!this->m_hasBallooning)
        return;

    qint64 maxDynMinBytes = dynamicMaxBytes;
    if (this->m_maxDynMin >= 0 && static_cast<qint64>(this->m_maxDynMin) < maxDynMinBytes)
    {
        maxDynMinBytes = static_cast<qint64>(this->m_maxDynMin);
        if (maxDynMinBytes < staticMinBytes)
            maxDynMinBytes = staticMinBytes;
    }
    if (maxDynMinBytes < dynamicMinBytes)
        maxDynMinBytes = dynamicMinBytes;

    qint64 minDynMinBytes = staticMinBytes;
    qint64 ratioLimitBytes = static_cast<qint64>(staticMaxBytes * ratio);
    if (ratioLimitBytes > minDynMinBytes)
        minDynMinBytes = ratioLimitBytes;
    if (minDynMinBytes > dynamicMinBytes)
        minDynMinBytes = dynamicMinBytes;

    qint64 maxStaticMaxBytes = maxMemoryBytes;
    if (this->m_maxDynMin >= 0 && maxMemoryBytes * ratio > this->m_maxDynMin)
        maxStaticMaxBytes = static_cast<qint64>(this->m_maxDynMin / ratio);
    if (maxStaticMaxBytes < staticMaxBytes)
        maxStaticMaxBytes = staticMaxBytes;

    this->ui->spinnerDynMin->SetRangeInBytes(minDynMinBytes, maxDynMinBytes);

    qint64 dynMaxMinBytes = dynamicMinBytes > minMemoryBytes ? dynamicMinBytes : minMemoryBytes;
    const bool advanced = this->ui->checkBoxAdvanced->isChecked();
    const qint64 dynamicMaximum = advanced ? qMin(maxStaticMaxBytes, staticMaxBytes) : maxStaticMaxBytes;
    this->ui->spinnerDynMax->SetRangeInBytes(dynMaxMinBytes, dynamicMaximum);
    this->ui->spinnerStaticMax->SetRangeInBytes(qMax(minMemoryBytes, this->currentDynamicMaxBytes()), maxStaticMaxBytes);

    this->ui->vmShinyBar->SetRanges(minDynMinBytes, maxDynMinBytes,
                                    dynamicMinBytes, dynamicMaximum,
                                    this->unitName());

    if (this->currentDynamicMinBytes() > this->currentDynamicMaxBytes())
        this->ui->spinnerDynMin->setValue(this->ui->spinnerDynMax->value());
}

void BallooningDialog::updateShinyBar()
{
    if (!this->m_vm)
        return;

    this->ui->vmShinyBar->ChangeSettings(this->currentStaticMinBytes(),
                                         this->currentDynamicMinBytes(),
                                         this->currentDynamicMaxBytes(),
                                         this->currentStaticMaxBytes());
}

void BallooningDialog::setIncrements()
{
    qint64 staticMaxBytes = this->currentStaticMaxBytes();
    qint64 incrementBytes = this->calcIncrementBytes(staticMaxBytes);
    this->ui->spinnerFixed->SetSingleStepBytes(incrementBytes);
    this->ui->spinnerDynMin->SetSingleStepBytes(incrementBytes);
    this->ui->spinnerDynMax->SetSingleStepBytes(incrementBytes);
    this->ui->spinnerStaticMin->SetSingleStepBytes(incrementBytes);
    this->ui->spinnerStaticMax->SetSingleStepBytes(incrementBytes);
    this->ui->vmShinyBar->SetIncrement(incrementBytes);
}

void BallooningDialog::setSpinnerEnabled(bool fixed, bool dynamic)
{
    this->ui->spinnerFixed->setEnabled(fixed);
    this->ui->spinnerStaticMax->setEnabled(dynamic);
    this->ui->labelStaticMax->setEnabled(dynamic);
    this->ui->spinnerDynMin->setEnabled(dynamic);
    this->ui->spinnerDynMax->setEnabled(dynamic);
    this->ui->labelDynMin->setEnabled(dynamic);
    this->ui->labelDynMax->setEnabled(dynamic);
    this->ui->dynamicDetailsWidget->setEnabled(dynamic);
}

void BallooningDialog::onFixedRadioToggled(bool checked)
{
    // C# Reference: VMMemoryControlsBasic.cs radioFixed.CheckedChanged
    if (checked)
    {
        this->setSpinnerEnabled(true, false);
        this->setIncrements();
        this->updateSpinnerRanges();
        this->updateShinyBar();
    }
}

void BallooningDialog::onDynamicRadioToggled(bool checked)
{
    // C# Reference: VMMemoryControlsBasic.cs radioDynamic.CheckedChanged
    if (checked)
    {
        this->setSpinnerEnabled(false, true);
        this->setIncrements();
        this->updateSpinnerRanges();
        this->updateShinyBar();
    }
}

void BallooningDialog::onFixedValueChanged(double /*value*/)
{
    // C# Reference: VMMemoryControlsBasic.cs FixedSpinner_ValueChanged
    this->ui->radioFixed->setChecked(true);
    this->setIncrements();
    this->updateSpinnerRanges();
    this->updateShinyBar();
}

void BallooningDialog::onDynMinValueChanged(double value)
{
    // C# Reference: VMMemoryControlsBasic.cs DynamicSpinners_ValueChanged
    this->ui->radioDynamic->setChecked(true);

    // Ensure min <= max
    if (value > this->ui->spinnerDynMax->value())
    {
        this->ui->spinnerDynMax->setValue(value);
    }

    this->setIncrements();
    this->updateSpinnerRanges();
    this->updateShinyBar();
}

void BallooningDialog::onDynMaxValueChanged(double value)
{
    // C# Reference: VMMemoryControlsBasic.cs DynamicSpinners_ValueChanged
    this->ui->radioDynamic->setChecked(true);

    // Ensure min <= max
    if (value < this->ui->spinnerDynMin->value())
    {
        this->ui->spinnerDynMin->setValue(value);
    }

    this->setIncrements();
    this->updateSpinnerRanges();
    this->updateShinyBar();
}

void BallooningDialog::onShinyBarSliderDragged()
{
    this->ui->radioDynamic->setChecked(true);

    this->ui->spinnerDynMin->SetValueInBytes(static_cast<qint64>(this->ui->vmShinyBar->DynamicMin()));
    this->ui->spinnerDynMax->SetValueInBytes(static_cast<qint64>(this->ui->vmShinyBar->DynamicMax()));

    this->setIncrements();
    this->updateSpinnerRanges();
}

void BallooningDialog::onAdvancedToggled(bool checked)
{
    this->ui->advancedWidget->setVisible(checked);
    this->updateSpinnerRanges();
    this->updateShinyBar();
}

void BallooningDialog::onStaticMinValueChanged(double /*value*/)
{
    if (this->ui->checkBoxAdvanced->isChecked())
    {
        this->updateSpinnerRanges();
        this->updateShinyBar();
    }
}

void BallooningDialog::onStaticMaxValueChanged(double)
{
    this->updateSpinnerRanges();
    this->updateShinyBar();
}

void BallooningDialog::onUnitsChanged(int index)
{
    MemorySpinner::Unit newUnit = index == 1 ? MemorySpinner::Unit::GB : MemorySpinner::Unit::MB;
    if (newUnit == this->m_memoryUnit)
        return;

    this->m_memoryUnit = newUnit;
    this->applyUnitToSpinners();
    this->setIncrements();
    this->updateSpinnerRanges();
    this->updateShinyBar();
}

void BallooningDialog::applyUnitToSpinners()
{
    this->ui->spinnerFixed->SetUnit(this->m_memoryUnit);
    this->ui->spinnerDynMin->SetUnit(this->m_memoryUnit);
    this->ui->spinnerDynMax->SetUnit(this->m_memoryUnit);
    this->ui->spinnerStaticMin->SetUnit(this->m_memoryUnit);
    this->ui->spinnerStaticMax->SetUnit(this->m_memoryUnit);
}

qint64 BallooningDialog::currentDynamicMinBytes() const
{
    if (this->ui->radioDynamic->isChecked())
        return this->ui->spinnerDynMin->GetValueInBytes();
    return this->ui->spinnerFixed->GetValueInBytes();
}

qint64 BallooningDialog::currentDynamicMaxBytes() const
{
    if (this->ui->radioDynamic->isChecked())
        return this->ui->spinnerDynMax->GetValueInBytes();
    return this->ui->spinnerFixed->GetValueInBytes();
}

qint64 BallooningDialog::currentStaticMaxBytes() const
{
    if (this->ui->radioDynamic->isChecked())
        return this->ui->checkBoxAdvanced->isChecked()
            ? this->ui->spinnerStaticMax->GetValueInBytes() : this->ui->spinnerDynMax->GetValueInBytes();
    return this->ui->spinnerFixed->GetValueInBytes();
}

qint64 BallooningDialog::currentStaticMinBytes() const
{
    if (this->ui->checkBoxAdvanced->isChecked())
        return this->ui->spinnerStaticMin->GetValueInBytes();
    return this->m_originalStaticMin;
}

qint64 BallooningDialog::calcIncrementBytes(qint64 staticMaxBytes) const
{
    if (this->m_memoryUnit == MemorySpinner::Unit::GB)
        return staticMaxBytes < (10 * BINARY_GIGA) ? (BINARY_GIGA / 10) : BINARY_GIGA;

    qint64 increment = BINARY_MEGA;
    while (increment < staticMaxBytes / 8 && increment < 128 * BINARY_MEGA)
        increment *= 2;

    return increment;
}

QString BallooningDialog::unitName() const
{
    return this->m_memoryUnit == MemorySpinner::Unit::GB ? QStringLiteral("GB") : QStringLiteral("MB");
}

double BallooningDialog::getMemoryRatio() const
{
    const double defaultRatio = 0.25;
    if (!this->m_connection || !this->m_connection->GetCache())
        return defaultRatio;

    QList<QVariantMap> pools = this->m_connection->GetCache()->GetAllData("pool");
    if (pools.isEmpty())
        return defaultRatio;

    QVariantMap otherConfig = pools.first().value("other_config").toMap();
    double result = 0;
    for (const auto& vm : this->m_vms)
    {
        const QString key = vm && vm->IsHVM() ? "memory-ratio-hvm" : "memory-ratio-pv";
        bool ok = false;
        double ratio = otherConfig.value(key).toString().toDouble(&ok);
        if (!ok || ratio <= 0.0 || ratio > 1.0)
            ratio = defaultRatio;
        result = qMax(result, ratio);
    }
    return result > 0 ? result : defaultRatio;
}

double BallooningDialog::calcMaxDynMin() const
{
    if (!this->m_connection || !this->m_connection->GetCache() || !this->m_vm)
        return -1.0;

    QString powerState = this->m_vm->GetPowerState();
    if (powerState != "Running" && powerState != "Paused")
        return -1.0;

    QSharedPointer<Host> host = this->m_vm->GetResidentOnHost();
    if (!host || !host->IsValid())
        return -1.0;

    QSharedPointer<HostMetrics> hostMetrics = host->GetMetrics();
    qint64 totalMemory = hostMetrics ? hostMetrics->GetMemoryTotal() : 0;
    if (totalMemory == 0)
        return -1.0;

    qint64 sumDynMin = host->MemoryOverhead();
    QList<QSharedPointer<VM>> residentVMs = host->GetResidentVMs();
    for (const QSharedPointer<VM>& vm : residentVMs)
    {
        if (!vm || !vm->IsValid())
            continue;

        sumDynMin += vm->MemoryOverhead();

        if (vm->IsControlDomain())
        {
            QSharedPointer<VMMetrics> vmMetrics = vm->GetMetrics();
            if (vmMetrics)
                sumDynMin += vmMetrics->GetMemoryActual();
        } else if (!this->m_vms.contains(vm))
        {
            sumDynMin += vm->GetMemoryDynamicMin();
        }
    }

    qint64 maxDynMin = totalMemory - sumDynMin;
    if (maxDynMin < 0)
        maxDynMin = 0;

    return static_cast<double>(maxDynMin) / qMax(1, static_cast<int>(this->m_vms.size()));
}

bool BallooningDialog::vmUsesBallooning() const
{
    return this->m_originalDynamicMax != this->m_originalStaticMax && this->m_vm->SupportsBallooning();
}

qint64 BallooningDialog::getMemorySpinnerMax() const
{
    qint64 maximum = std::numeric_limits<qint64>::max();
    for (const auto& vm : this->m_vms)
    {
        if (!vm)
            continue;
        qint64 allowed = qMax(vm->GetMemoryStaticMax(), BINARY_TERA);
        QDomDocument doc;
        if (doc.setContent(vm->Recommendations()))
        {
            const auto restrictions = doc.elementsByTagName("restriction");
            for (int i = 0; i < restrictions.count(); ++i)
            {
                const auto element = restrictions.at(i).toElement();
                if (element.attribute("field") == "memory-static-max")
                {
                    bool ok = false;
                    const qint64 value = element.attribute("max").toLongLong(&ok);
                    if (ok)
                        allowed = qMax(vm->GetMemoryStaticMax(), value);
                    break;
                }
            }
        }
        maximum = qMin(maximum, allowed);
    }
    return maximum == std::numeric_limits<qint64>::max() ? this->m_originalStaticMax : maximum;
}

bool BallooningDialog::validateMemorySettings() const
{
    // C# Reference: VMMemoryControlsEdit.cs ChangeMemorySettings()

    if (this->ui->radioFixed->isChecked())
    {
        // Fixed mode: all values are the same
        qint64 memoryBytes = this->ui->spinnerFixed->GetValueInBytes();
        if (memoryBytes < 128 * BINARY_MEGA)
        {
            return false;
        }
        if (this->ui->checkBoxAdvanced->isChecked())
        {
            qint64 staticMin = this->ui->spinnerStaticMin->GetValueInBytes();
            if (staticMin > memoryBytes)
                return false;
        }
    } else
    {
        // Dynamic mode: validate range
        qint64 dynMin = this->ui->spinnerDynMin->GetValueInBytes();
        qint64 dynMax = this->ui->spinnerDynMax->GetValueInBytes();

        if (dynMin > dynMax || dynMax > this->currentStaticMaxBytes())
        {
            return false;
        }

        if (dynMin < 128 * BINARY_MEGA || dynMax < 128 * BINARY_MEGA)
        {
            return false;
        }

        if (this->ui->checkBoxAdvanced->isChecked())
        {
            qint64 staticMin = this->ui->spinnerStaticMin->GetValueInBytes();
            if (staticMin > dynMin || staticMin > dynMax)
                return false;
        }
    }

    return true;
}

bool BallooningDialog::applyMemoryChanges()
{
    // C# Reference: VMMemoryControlsEdit.cs ChangeMemorySettings()
    // C# Reference: BallooningDialog.cs buttonOK_Click line 78

    if (this->m_vms.isEmpty() || !std::all_of(this->m_vms.cbegin(), this->m_vms.cend(), [this](const auto& vm)
        { return vm && vm->IsValid() && vm->GetConnection() == this->m_connection &&
                 (this->m_vms.size() == 1 || vm->CanEditMemory()); }))
    {
        QMessageBox::warning(this, tr("Memory Settings"), tr("The selected VMs have changed or can no longer be edited. Reopen the memory editor."));
        return false;
    }
    if (!this->validateMemorySettings())
    {
        QMessageBox::warning(this, tr("Invalid Memory Settings"), tr("Please ensure memory values are valid."));
        return false;
    }

    qint64 staticMin, staticMax, dynamicMin, dynamicMax;

    if (this->ui->radioFixed->isChecked())
    {
        // Fixed allocation: all limits set to same value
        qint64 fixedBytes = this->ui->spinnerFixed->GetValueInBytes();
        staticMin = this->ui->checkBoxAdvanced->isChecked()
            ? this->ui->spinnerStaticMin->GetValueInBytes()
            : this->m_originalStaticMin;
        staticMax = fixedBytes;
        dynamicMin = fixedBytes;
        dynamicMax = fixedBytes;
    } else
    {
        // Dynamic allocation
        dynamicMin = this->ui->spinnerDynMin->GetValueInBytes();
        dynamicMax = this->ui->spinnerDynMax->GetValueInBytes();

        staticMax = this->currentStaticMaxBytes();

        // Static min stays as original for dynamic allocation
        staticMin = this->ui->checkBoxAdvanced->isChecked()
            ? this->ui->spinnerStaticMin->GetValueInBytes()
            : this->m_originalStaticMin;
    }

    if ((this->m_originalStaticMax / BINARY_MEGA) == (staticMax / BINARY_MEGA))
    {
        // Avoid false changes from rounding
        if (dynamicMin == staticMax)
            dynamicMin = this->m_originalStaticMax;
        if (dynamicMax == staticMax)
            dynamicMax = this->m_originalStaticMax;
        staticMax = this->m_originalStaticMax;
    }

    const bool advanced = this->ui->checkBoxAdvanced->isChecked();
    bool anyChanged = false;
    bool needsRestart = false;
    for (const auto& vm : this->m_vms)
    {
        const qint64 minimum = advanced ? staticMin : vm->GetMemoryStaticMin();
        const bool changedStatic = minimum != vm->GetMemoryStaticMin() || staticMax != vm->GetMemoryStaticMax();
        anyChanged |= changedStatic || dynamicMin != vm->GetMemoryDynamicMin() || dynamicMax != vm->GetMemoryDynamicMax();
        needsRestart |= changedStatic && !vm->IsHalted();
    }
    if (!anyChanged)
        return true;
    const bool deferReboot = false;
    if (needsRestart)
    {
        const bool forceShutdown = std::any_of(this->m_vms.cbegin(), this->m_vms.cend(), [](const auto& vm)
            { return !vm->IsHalted() && !vm->GetAllowedOperations().contains("clean_shutdown"); });
        QString message = this->m_vms.size() == 1
            ? tr("Changing the maximum memory for this VM requires it to be shut down and restarted.")
            : tr("Changing maximum memory requires the affected running VMs to be shut down and restarted.");
        if (forceShutdown)
            message += tr(" VMs without clean shutdown support will be force shut down.");
        message += tr(" Continue?");
        if (QMessageBox::question(this, tr("Confirm Memory Change"), message, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
            return false;
    }

    // Create and execute the memory settings action
    if (!this->m_connection)
    {
        QMessageBox::critical(this, tr("Error"), tr("No connection available"));
        return false;
    }

    if (!this->m_vm || !this->m_vm->IsValid())
    {
        QMessageBox::critical(this, tr("Error"), tr("VM not found in cache"));
        return false;
    }

    QList<AsyncOperation*> actions;
    for (const auto& vm : this->m_vms)
    {
        const qint64 minimum = advanced ? staticMin : vm->GetMemoryStaticMin();
        if (minimum == vm->GetMemoryStaticMin() && staticMax == vm->GetMemoryStaticMax() &&
            dynamicMin == vm->GetMemoryDynamicMin() && dynamicMax == vm->GetMemoryDynamicMax())
            continue;
        actions.append(new ChangeMemorySettingsAction(vm, minimum, dynamicMin, dynamicMax, staticMax, deferReboot));
    }
    if (actions.isEmpty())
        return true;
    AsyncOperation* operation = actions.size() == 1 ? actions.first()
        : new MultipleAction(this->m_connection, tr("Changing Memory Settings"), tr("Changing VM memory settings..."),
                             tr("Memory settings changed"), actions, false, true, false);
    ActionProgressDialog progressDialog(operation, this);
    progressDialog.setWindowTitle(tr("Changing Memory Settings"));
    return progressDialog.exec() == QDialog::Accepted;
}

void BallooningDialog::onAccepted()
{
    // C# Reference: BallooningDialog.cs buttonOK_Click

    if (this->ApplyChanges())
    {
        accept();
    } else
    {
        // Don't close dialog if action failed
        // User can try again or cancel
    }
}
