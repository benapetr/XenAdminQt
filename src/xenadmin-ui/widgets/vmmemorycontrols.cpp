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

#include "vmmemorycontrols.h"
#include "ui_vmmemorycontrols.h"
#include "../dialogs/ballooningdialog.h"
#include "../dialogs/ballooningwizard.h"
#include "../mainwindow.h"
#include <QTimer>
#include <QPushButton>
#include <algorithm>
#include "xenlib/xen/vmmetrics.h"
#include "xenlib/utils/misc.h"
#include <QVBoxLayout>

VMMemoryControls::VMMemoryControls(QWidget* parent) : QWidget(parent), ui(new Ui::VMMemoryControls)
{
    this->ui->setupUi(this);
    this->ui->gridLayout->setColumnStretch(0, 1);
    connect(this->ui->editButton, &QPushButton::clicked, this, [this]()
    {
        const auto vms = this->m_vms;
        // Cache updates can rebuild/delete this row while a modal editor runs.
        QTimer::singleShot(0, MainWindow::instance(), [vms]()
        {
            if (vms.isEmpty() || !std::all_of(vms.cbegin(), vms.cend(), [](const auto& vm) { return vm && vm->CanEditMemory(); }))
                return;
            if (vms.size() == 1)
            {
                BallooningDialog dialog(vms.first(), MainWindow::instance());
                dialog.exec();
            } else
            {
                BallooningWizard wizard(vms, MainWindow::instance());
                wizard.exec();
            }
        });
    });
}

VMMemoryControls::~VMMemoryControls()
{
    this->UnregisterHandlers();
    delete this->ui;
}

void VMMemoryControls::SetVMs(const QList<QSharedPointer<VM>>& vms)
{
    this->UnregisterHandlers();
    
    this->m_vms = vms;
    
    if (this->m_vms.isEmpty())
    {
        return;
    }
    
    // Subscribe to VM property changes
    for (const QSharedPointer<VM>& vm : this->m_vms)
    {
        if (vm && !vm->IsEvicted())
        {
            connect(vm.data(), &XenObject::DataChanged, this, &VMMemoryControls::onVMDataChanged);
            
            // Subscribe to metrics changes
            QSharedPointer<VMMetrics> metrics = vm->GetMetrics();
            if (metrics && !metrics->IsEvicted())
            {
                connect(metrics.data(), &XenObject::DataChanged, this, &VMMemoryControls::onVMMetricsChanged);
            }
        }
    }
    
    this->Refresh();
}

void VMMemoryControls::UnregisterHandlers()
{
    for (const QSharedPointer<VM>& vm : this->m_vms)
    {
        if (vm && !vm->IsEvicted())
        {
            disconnect(vm.data(), nullptr, this, nullptr);
            
            QSharedPointer<VMMetrics> metrics = vm->GetMetrics();
            if (metrics && !metrics->IsEvicted())
            {
                disconnect(metrics.data(), nullptr, this, nullptr);
            }
        }
    }
}

void VMMemoryControls::Refresh()
{
    if (this->m_vms.isEmpty())
    {
        this->ui->editButton->setVisible(false);
        // Clear all values
        this->ui->valueDynMin->setText("");
        this->ui->valueDynMax->setText("");
        this->ui->valueStatMax->setText("");
        return;
    }
    
    // Use first VM for display (C# does the same)
    QSharedPointer<VM> vm0 = this->m_vms.first();
    if (!vm0 || vm0->IsEvicted())
    {
        return;
    }
    
    this->ui->editButton->setVisible(std::all_of(this->m_vms.cbegin(), this->m_vms.cend(),
        [](const auto& vm) { return vm && vm->CanEditMemory(); }));

    // Update VMShinyBar
    this->ui->vmShinyBar->Populate(this->m_vms, false);
    
    // Check if VM supports ballooning
    bool supportsBallooning = vm0->SupportsBallooning();
    
    if (supportsBallooning)
    {
        // Show dynamic memory settings
        qint64 dynMin = vm0->GetMemoryDynamicMin();
        qint64 dynMax = vm0->GetMemoryDynamicMax();
        qint64 statMax = vm0->GetMemoryStaticMax();
        
        this->ui->valueDynMin->setText(Misc::FormatSize(dynMin));
        this->ui->valueDynMax->setText(Misc::FormatSize(dynMax));
        
        // Hide static max if it's the same as dynamic max
        if (dynMax == statMax)
        {
            this->ui->labelStatMax->setVisible(false);
            this->ui->valueStatMax->setVisible(false);
        }
        else
        {
            this->ui->labelStatMax->setVisible(true);
            this->ui->valueStatMax->setVisible(true);
            this->ui->valueStatMax->setText(Misc::FormatSize(statMax));
        }
        
        this->ui->labelDynMin->setText(tr("Dynamic Minimum:"));
        this->ui->labelDynMax->setVisible(true);
        this->ui->valueDynMax->setVisible(true);
    }
    else
    {
        // For VMs without ballooning, just show static memory as "Memory"
        qint64 statMax = vm0->GetMemoryStaticMax();
        this->ui->valueDynMin->setText(Misc::FormatSize(statMax));
        this->ui->labelDynMin->setText(tr("Memory:"));
        
        // Hide dynamic max and static max rows
        this->ui->labelDynMax->setVisible(false);
        this->ui->valueDynMax->setVisible(false);
        this->ui->labelStatMax->setVisible(false);
        this->ui->valueStatMax->setVisible(false);
    }
}

void VMMemoryControls::onVMDataChanged()
{
    // Refresh when VM properties change (power_state, name, memory settings)
    this->Refresh();
}

void VMMemoryControls::onVMMetricsChanged()
{
    // Refresh when VM metrics change (memory_actual)
    this->Refresh();
}

