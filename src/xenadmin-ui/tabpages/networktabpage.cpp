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

#include "networktabpage.h"
#include "ui_networktabpage.h"
#include "../settingsmanager.h"
#include "xenlib/xen/friendlyerrornames.h"
#include "../dialogs/newnetworkwizard.h"
#include "../dialogs/networkpropertiesdialog.h"
#include "../dialogs/networkingpropertiesdialog.h"
#include "../dialogs/vifdialog.h"
#include "../dialogs/actionprogressdialog.h"
#include "../iconmanager.h"
#include "../mainwindow.h"
#include "../widgets/tableclipboardutils.h"
#include "xenlib/xen/session.h"
#include "xenlib/xen/vm.h"
#include "xenlib/xen/vif.h"
#include "xenlib/xen/pif.h"
#include "xenlib/xen/network.h"
#include "xenlib/xen/network_sriov.h"
#include "xenlib/xen/host.h"
#include "xenlib/xen/pool.h"
#include "xenlib/xen/vlan.h"
#include "xenlib/xen/vmguestmetrics.h"
#include "xenlib/xencache.h"
#include "xenlib/xen/actions/vif/deletevifaction.h"
#include "xenlib/xen/actions/vif/plugvifaction.h"
#include "xenlib/xen/actions/vif/unplugvifaction.h"
#include "xenlib/xen/actions/vif/createvifaction.h"
#include "xenlib/xen/actions/vif/updatevifaction.h"
#include "xenlib/xen/actions/network/networkaction.h"
#include "xenlib/utils/misc.h"
#include "commands/network/destroybondcommand.h"
#include <QTableWidgetItem>
#include <QMessageBox>
#include <QDebug>
#include <QMenu>
#include <QClipboard>
#include <QApplication>

NetworkTabPage::NetworkTabPage(QWidget* parent) : BaseTabPage(parent), ui(new Ui::NetworkTabPage)
{
    this->ui->setupUi(this);

    // Set up table properties
    this->ui->networksTable->horizontalHeader()->setStretchLastSection(true);
    this->ui->ipConfigTable->horizontalHeader()->setStretchLastSection(true);
    this->ui->networksTable->horizontalHeader()->setSortIndicatorShown(true);
    this->ui->ipConfigTable->horizontalHeader()->setSortIndicatorShown(true);
    this->ui->networksTable->setSortingEnabled(true);
    this->ui->ipConfigTable->setSortingEnabled(true);
    this->ui->networksTable->setIconSize(QSize(16, 16));
    this->ui->ipConfigTable->setIconSize(QSize(16, 16));

    // Disable editing
    this->ui->networksTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    this->ui->ipConfigTable->setEditTriggers(QAbstractItemView::NoEditTriggers);

    // Set icon column width to minimum
    this->ui->ipConfigTable->setColumnWidth(1, 20);
    this->ui->networksTable->setColumnWidth(0, 24);

    // Enable context menus
    this->ui->networksTable->setContextMenuPolicy(Qt::CustomContextMenu);
    this->ui->ipConfigTable->setContextMenuPolicy(Qt::CustomContextMenu);

    // Connect button signals (matches C# flowLayoutPanel1 buttons)
    connect(this->ui->addButton, &QPushButton::clicked, this, &NetworkTabPage::onAddNetwork);
    connect(this->ui->propertiesButton, &QPushButton::clicked, this, &NetworkTabPage::onEditNetwork);
    connect(this->ui->removeButton, &QPushButton::clicked, this, &NetworkTabPage::onRemoveNetwork);
    connect(this->ui->activateButton, &QPushButton::clicked, this, &NetworkTabPage::onActivateToggle);
    connect(this->ui->configureButton, &QPushButton::clicked, this, &NetworkTabPage::onConfigureClicked);
    connect(this->ui->networksTable, &QTableWidget::customContextMenuRequested, this, &NetworkTabPage::showNetworksContextMenu);
    connect(this->ui->ipConfigTable, &QTableWidget::customContextMenuRequested, this, &NetworkTabPage::showIPConfigContextMenu);
    connect(this->ui->networksTable, &QTableWidget::itemSelectionChanged, this, &NetworkTabPage::onNetworksTableSelectionChanged);
    connect(this->ui->networksTable, &QTableWidget::itemDoubleClicked, this, &NetworkTabPage::onNetworksTableDoubleClicked);
    connect(this->ui->ipConfigTable, &QTableWidget::itemDoubleClicked, this, &NetworkTabPage::onIpConfigTableDoubleClicked);
}

NetworkTabPage::~NetworkTabPage()
{
    delete this->ui;
}

bool NetworkTabPage::IsApplicableForObjectType(XenObjectType objectType) const
{
    // Network tab is applicable to VMs, Hosts, and Pools
    // For VMs: shows network interfaces (VIFs)
    // For Hosts/Pools: shows network infrastructure
    return objectType == XenObjectType::VM || objectType == XenObjectType::Host || objectType == XenObjectType::Pool;
}

void NetworkTabPage::refreshContent()
{
    if (!this->m_object)
    {
        this->ui->networksTable->setRowCount(0);
        this->ui->ipConfigTable->setRowCount(0);
        return;
    }

    XenObjectType object_type = this->m_object->GetObjectType();

    if (object_type == XenObjectType::VM)
    {
        // Show only networks section for VMs (VIFs)
        // Hide IP configuration (that's for hosts/pools)
        this->ui->networksGroup->setVisible(true);
        this->ui->ipConfigurationGroup->setVisible(false);

        // Set up VIF columns for VMs
        this->setupVifColumns();
        this->populateVIFsForVM();
    } else if (object_type == XenObjectType::Host)
    {
        // Show both sections for hosts
        this->ui->networksGroup->setVisible(true);
        this->ui->ipConfigurationGroup->setVisible(true);

        // Set up network infrastructure columns
        this->setupNetworkColumns();
        this->populateNetworksForHost();
        this->populateIPConfigForHost();
        this->updateConfigureButton();
    } else if (object_type == XenObjectType::Pool)
    {
        // Show both sections for pools
        this->ui->networksGroup->setVisible(true);
        this->ui->ipConfigurationGroup->setVisible(true);

        // Set up network infrastructure columns
        this->setupNetworkColumns();
        this->populateNetworksForPool();
        this->populateIPConfigForPool();
        this->updateConfigureButton();
    }
}

void NetworkTabPage::removeObject()
{
    if (!this->m_connection)
        return;

    XenCache* cache = this->m_connection->GetCache();
    disconnect(cache, &XenCache::itemChanged, this, &NetworkTabPage::onCacheObjectChanged);
    disconnect(cache, &XenCache::itemRemoved, this, &NetworkTabPage::onCacheObjectRemoved);
    disconnect(cache, &XenCache::bulkUpdateComplete, this, &NetworkTabPage::onCacheBulkUpdateComplete);
}

void NetworkTabPage::updateObject()
{
    XenCache* cache = this->m_connection ? this->m_connection->GetCache() : nullptr;
    connect(cache, &XenCache::itemChanged, this, &NetworkTabPage::onCacheObjectChanged, Qt::UniqueConnection);
    connect(cache, &XenCache::itemRemoved, this, &NetworkTabPage::onCacheObjectRemoved, Qt::UniqueConnection);
    connect(cache, &XenCache::bulkUpdateComplete, this, &NetworkTabPage::onCacheBulkUpdateComplete, Qt::UniqueConnection);
}

void NetworkTabPage::setupVifColumns()
{
    // Set up columns for VM VIFs (Virtual Interfaces)
    // Matches C# NetworkList.AddVifColumns()
    this->ui->networksTable->clear();
    this->ui->networksTable->setColumnCount(7);

    QStringList headers;
    headers << "" << "Device" << "MAC" << "Limit" << "Network" << "IP Address" << "Active";
    this->ui->networksTable->setHorizontalHeaderLabels(headers);

    // Set column widths
    this->ui->networksTable->setColumnWidth(0, 24);  // Icon
    this->ui->networksTable->setColumnWidth(1, 80);  // Device
    this->ui->networksTable->setColumnWidth(2, 140); // MAC
    this->ui->networksTable->setColumnWidth(3, 100); // Limit
    this->ui->networksTable->setColumnWidth(4, 150); // Network
    this->ui->networksTable->setColumnWidth(5, 150); // IP Address
    this->ui->networksTable->setColumnWidth(6, 80);  // Active

    // Last column should stretch
    this->ui->networksTable->horizontalHeader()->setStretchLastSection(false);
    this->ui->networksTable->horizontalHeader()->setSectionResizeMode(5, QHeaderView::Stretch);
}

void NetworkTabPage::setupNetworkColumns()
{
    // Set up columns for Host/Pool networks
    // Matches C# NetworkList.AddNetworkColumns()
    this->ui->networksTable->clear();
    this->ui->networksTable->setColumnCount(10);

    QStringList headers;
    headers << "" << "Name" << "Description" << "NIC" << "VLAN" << "Auto"
            << "Link Status" << "MAC" << "MTU" << "SR-IOV";
    this->ui->networksTable->setHorizontalHeaderLabels(headers);

    // Set column widths
    this->ui->networksTable->setColumnWidth(0, 24);  // Icon
    this->ui->networksTable->setColumnWidth(1, 150); // Name
    this->ui->networksTable->setColumnWidth(3, 80);  // NIC
    this->ui->networksTable->setColumnWidth(4, 60);  // VLAN
    this->ui->networksTable->setColumnWidth(5, 60);  // Auto
    this->ui->networksTable->setColumnWidth(6, 100); // Link Status
    this->ui->networksTable->setColumnWidth(7, 140); // MAC
    this->ui->networksTable->setColumnWidth(8, 60);  // MTU
    this->ui->networksTable->setColumnWidth(9, 80);  // SR-IOV

    // Description column should stretch
    this->ui->networksTable->horizontalHeader()->setStretchLastSection(false);
    this->ui->networksTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
}

void NetworkTabPage::populateVIFsForVM()
{
    const TableClipboardUtils::SortState sortState = TableClipboardUtils::CaptureSortState(this->ui->networksTable);
    this->ui->networksTable->setSortingEnabled(false);

    // Clear the table
    this->ui->networksTable->setRowCount(0);

    QSharedPointer<VM> vm = qSharedPointerDynamicCast<VM>(this->m_object);

    if (!vm)
    {
        qDebug() << "NetworkTabPage::populateVIFsForVM - No object";
        TableClipboardUtils::RestoreSortState(this->ui->networksTable, sortState, 1, Qt::AscendingOrder);
        return;
    }

    if (!vm->GetConnection())
    {
        qDebug() << "NetworkTabPage::populateVIFsForVM - No connection";
        TableClipboardUtils::RestoreSortState(this->ui->networksTable, sortState, 1, Qt::AscendingOrder);
        return;
    }

    // Match C# logic: Resolve VIF objects from VM
    // C#: List<VIF> vifs = vm.Connection.ResolveAll(vm.VIFs);
    QList<QSharedPointer<VIF>> vifs = vm->GetVIFs();
    if (vifs.isEmpty())
    {
        qDebug() << "NetworkTabPage::populateVIFsForVM - No VIFs found for VM";
        return;
    }

    // Get guest_metrics reference for IP addresses
    // C#: VM_guest_metrics vmGuestMetrics = vm.Connection.Resolve(vm.guest_metrics);
    QString guestMetricsRef = vm->GetGuestMetricsRef();
    QSharedPointer<VMGuestMetrics> guestMetrics;
    QVariantMap networks;

    XenCache* cache = vm->GetCache();

    if (!guestMetricsRef.isEmpty() && guestMetricsRef != XENOBJECT_NULL)
    {
        // Resolve guest_metrics from cache to get network info (IP addresses)
        guestMetrics = cache->ResolveObject<VMGuestMetrics>(guestMetricsRef);
        if (guestMetrics && guestMetrics->IsValid())
        {
            networks = guestMetrics->GetNetworks();
            //qDebug() << "NetworkTabPage::populateVIFsForVM - Guest metrics networks:" << networks.keys();
        }
    }

    QList<QSharedPointer<VIF>> visibleVifs;
    visibleVifs.reserve(vifs.size());
    for (const QSharedPointer<VIF>& vif : vifs)
    {
        if (!vif || !vif->IsValid())
        {
            continue;
        }

        // C# NetworkList: don't show the guest installer network (CA-73056),
        // unless hidden objects are shown (CA-218956)
        QSharedPointer<Network> network = vif->GetNetwork();
        if (network && network->IsValid() && network->IsGuestInstallerNetwork()
            && !SettingsManager::instance().GetShowHiddenObjects())
        {
            continue;
        }

        visibleVifs.append(vif);
    }

    // Sort VIFs by device number (matches C# vifs.Sort())
    std::sort(visibleVifs.begin(), visibleVifs.end(),
              [](const QSharedPointer<VIF>& a, const QSharedPointer<VIF>& b) {
                  return a->GetDevice().toInt() < b->GetDevice().toInt();
              });

    //qDebug() << "NetworkTabPage::populateVIFsForVM - Displaying" << vifs.size() << "VIFs";

    // Populate table with VIF information (matches C# VifRow structure)
    for (const QSharedPointer<VIF>& vif : visibleVifs)
    {
        int row = this->ui->networksTable->rowCount();
        this->ui->networksTable->insertRow(row);

        // Store VIF ref for later retrieval (used by getSelectedVifRef)
        QString vifRef = vif->OpaqueRef();

        // Column 0: Icon
        QSharedPointer<Network> iconNetwork = vif->GetNetwork();
        QTableWidgetItem* iconItem = new QTableWidgetItem();
        if (iconNetwork && iconNetwork->IsValid())
            iconItem->setIcon(IconManager::instance().GetIconForNetwork(iconNetwork.data()));
        else
            iconItem->setIcon(IconManager::instance().GetIconForNetwork(QVariantMap()));
        iconItem->setData(Qt::UserRole, vifRef); // Store ref as hidden data
        this->ui->networksTable->setItem(row, 0, iconItem);

        // Column 1: GetDevice (e.g., "0", "1", "2")
        // C#: DeviceCell.Value = Vif.device;
        QString device = vif->GetDevice();
        QTableWidgetItem* deviceItem = new QTableWidgetItem(device);
        this->ui->networksTable->setItem(row, 1, deviceItem);

        // Column 2: MAC address
        // C#: MacCell.Value = Helpers.GetMacString(Vif.MAC);
        QString mac = vif->GetMAC();
        // Format MAC address like C# Helpers.GetMacString() - insert colons
        if (mac.length() == 12 && !mac.contains(":"))
        {
            QString formattedMac;
            for (int i = 0; i < mac.length(); i += 2)
            {
                if (i > 0)
                    formattedMac += ":";
                formattedMac += mac.mid(i, 2);
            }
            mac = formattedMac;
        }
        this->ui->networksTable->setItem(row, 2, new QTableWidgetItem(mac));

        // Column 3: Limit (QoS bandwidth limit)
        // C#: LimitCell.Value = Vif.qos_algorithm_type != "" ? Vif.LimitString() : "";
        QString limit;
        QString qosAlgorithm = vif->QosAlgorithmType();
        if (!qosAlgorithm.isEmpty())
        {
            QVariantMap qosParams = vif->QosAlgorithmParams();
            if (qosParams.contains("kbps"))
            {
                // Format as "<value> kbps" like C# VIF.LimitString()
                QString kbps = qosParams.value("kbps").toString();
                limit = kbps + " kbps";
            }
        }
        this->ui->networksTable->setItem(row, 3, new QTableWidgetItem(limit));

        // Column 4: Network name
        // C#: NetworkCell.Value = Vif.NetworkName();
        QString networkName = "-";
        QSharedPointer<Network> network = vif->GetNetwork();
        if (network && network->IsValid())
            networkName = network->GetName();
        this->ui->networksTable->setItem(row, 4, new QTableWidgetItem(networkName));

        // Column 5: IP Address(es) from guest_metrics
        // C#: IpCell.Value = Vif.IPAddressesAsString();
        QString ipAddress;
        if (!networks.isEmpty())
        {
            QStringList ipAddresses;
            // Look for keys like "0/ip", "0/ipv4/0", "0/ipv6/0", etc.
            // C# VIF.IPAddressesAsString() searches for "<device>/ip*" keys
            QString devicePrefix = device + "/";
            for (auto it = networks.constBegin(); it != networks.constEnd(); ++it)
            {
                QString key = it.key();
                if (key.startsWith(devicePrefix) && key.contains("/ip"))
                {
                    QString ip = it.value().toString();
                    if (!ip.isEmpty())
                        ipAddresses.append(ip);
                }
            }

            if (!ipAddresses.isEmpty())
            {
                // Join multiple IPs with comma+space
                ipAddress = Misc::Deduplicate(ipAddresses).join(", ");
            }
        }
        this->ui->networksTable->setItem(row, 5, new QTableWidgetItem(ipAddress));

        // Column 6: Active status (currently_attached)
        // C#: AttachedCell.Value = Vif.currently_attached ? Messages.YES : Messages.NO;
        bool attached = vif->IsCurrentlyAttached();
        QString activeText = attached ? tr("Yes") : tr("No");
        this->ui->networksTable->setItem(row, 6, new QTableWidgetItem(activeText));
    }

    // Update button states after populating (matches C# UpdateEnablement call)
    TableClipboardUtils::RestoreSortState(this->ui->networksTable, sortState, 1, Qt::AscendingOrder);
    updateButtonStates();
}

void NetworkTabPage::populateNetworksForHost()
{
    const TableClipboardUtils::SortState sortState = TableClipboardUtils::CaptureSortState(this->ui->networksTable);
    this->ui->networksTable->setSortingEnabled(false);

    if (!this->m_object)
    {
        TableClipboardUtils::RestoreSortState(this->ui->networksTable, sortState, 1, Qt::AscendingOrder);
        return;
    }

    this->ui->networksTable->setRowCount(0);

    QList<QSharedPointer<Network>> networks = this->m_object->GetCache()->GetAll<Network>();

    for (const QSharedPointer<Network>& network : networks)
    {
        if (!network || !network->IsValid())
            continue;

        if (!shouldShowNetwork(network))
        {
            // qDebug() << "Skipping network:" << network->GetName();
            continue;
        }

        this->addNetworkRow(network);
    }

    TableClipboardUtils::RestoreSortState(this->ui->networksTable, sortState, 1, Qt::AscendingOrder);

    //qDebug() << "NetworkTabPage::populateNetworksForHost - Added" << this->ui->networksTable->rowCount() << "rows";
    this->updateButtonStates();
}

bool NetworkTabPage::shouldShowNetwork(QSharedPointer<Network> network)
{
    // Match C# Network.Show() behavior
    const bool showHiddenObjects = SettingsManager::instance().GetShowHiddenObjects();
    return network->Show(showHiddenObjects);
}

void NetworkTabPage::populateNetworksForPool()
{
    // For pools, show the same as hosts
    this->populateNetworksForHost();
}

void NetworkTabPage::addNetworkRow(QSharedPointer<Network> network)
{
    if (!network || !network->IsValid() || !this->m_object)
        return;

    XenCache* cache = this->m_object->GetCache();

    int row = this->ui->networksTable->rowCount();
    this->ui->networksTable->insertRow(row);

    QString name = network->GetName();
    QString description = network->GetDescription();

    QSharedPointer<PIF> pif;
    QList<QSharedPointer<PIF>> pifs = network->GetPIFs();

    if (this->m_object->GetObjectType() == XenObjectType::Host)
    {
        QSharedPointer<Host> host = qSharedPointerDynamicCast<Host>(this->m_object);
        QString hostRef = host ? host->OpaqueRef() : QString();
        for (const QSharedPointer<PIF>& currentPif : pifs)
        {
            if (!currentPif || !currentPif->IsValid())
                continue;
            if (!hostRef.isEmpty() && currentPif->GetHostRef() == hostRef)
            {
                pif = currentPif;
                break;
            }
        }
    } else if (this->m_object->GetObjectType() == XenObjectType::Pool && !pifs.isEmpty())
    {
        pif = pifs.first();
    }

    QString nicInfo = "-";
    QString vlanInfo = "-";
    QString autoInfo = network->IsAutomatic() == true ? "Yes" : "No";
    QString linkStatus = "-";
    QString macInfo = "-";
    QString mtuInfo = "-";
    QString sriovInfo = "No";

    // C# NetworkRow.UpdateDetails() logic - build NIC name, VLAN, Link Status, etc.
    if (pif && pif->IsValid())
    {
        // NIC name: Use C# PIF.Name() formatting ("NIC 0", "Bond 0+1").
        nicInfo = pif->GetName();

        // VLAN: Check if this is a VLAN interface
        // C#: VlanCell.Value = Helpers.VlanString(Pif);
        qint64 vlan = pif->GetVLAN();
        if (vlan >= 0)
        {
            vlanInfo = QString::number(vlan);
        } else
        {
            vlanInfo = "-";
        }

        // Link Status: Must check PIF_metrics.carrier, NOT currently_attached
        // C# NetworkRow.UpdateDetails(): LinkStatusCell.Value = Xmo is Pool ? Network.LinkStatusString() : Pif == null ? Messages.NONE : Pif.LinkStatusString();
        if (this->m_object->GetObjectType() == XenObjectType::Pool)
        {
            // For pools, aggregate link status across all PIFs (C# Network.LinkStatusString())
            linkStatus = network->GetLinkStatusString();
        } else
        {
            // For hosts, use PIF.LinkStatusString() - check PIF_metrics.carrier
            linkStatus = pif->GetLinkStatusString();
        }
        
        //qDebug() << "NetworkTabPage: Network" << name << "linkStatus:" << linkStatus;

        // MAC: Only show for physical NICs, not VLANs or tunnels
        // C#: MacCell.Value = Pif != null && Pif.IsPhysical() ? Pif.MAC : Messages.SPACED_HYPHEN;
        if (pif->IsPhysical())
        {
            macInfo = pif->GetMAC();
        } else
        {
            macInfo = "-";
        }

        // MTU: Network-level property
        // C#: MtuCell.Value = Network.CanUseJumboFrames() ? Network.MTU.ToString() : Messages.SPACED_HYPHEN;
        bool canUseJumboFrames = network->CanUseJumboFrames();
        if (canUseJumboFrames)
        {
            qint64 mtu = network->GetMTU();
            if (mtu > 0)
                mtuInfo = QString::number(mtu);
        }

        // SR-IOV: Check if PIF has network_sriov
        // C# NetworkRow.UpdateDetails() checks PIF.NetworkSriov()
        QString networkSriovRef = this->getPifNetworkSriov(pif);
        if (!networkSriovRef.isEmpty())
        {
            QSharedPointer<NetworkSriov> sriov = cache->ResolveObject<NetworkSriov>(networkSriovRef);
            bool requiresReboot = sriov && sriov->RequiresReboot();
            if (requiresReboot)
            {
                sriovInfo = "Reboot Required";
            } else
            {
                sriovInfo = "Yes";
            }
        } else
        {
            sriovInfo = "No";
        }
    }

    // Column 0: Icon
    QTableWidgetItem* iconItem = new QTableWidgetItem();
    iconItem->setIcon(IconManager::instance().GetIconForNetwork(network.data()));
    iconItem->setData(Qt::UserRole, network->OpaqueRef()); // Store network ref for later use
    this->ui->networksTable->setItem(row, 0, iconItem);

    // Column 1: Name
    QTableWidgetItem* nameItem = new QTableWidgetItem(name);
    this->ui->networksTable->setItem(row, 1, nameItem);
    this->ui->networksTable->setItem(row, 2, new QTableWidgetItem(description));
    this->ui->networksTable->setItem(row, 3, new QTableWidgetItem(nicInfo));
    this->ui->networksTable->setItem(row, 4, new QTableWidgetItem(vlanInfo));
    this->ui->networksTable->setItem(row, 5, new QTableWidgetItem(autoInfo));
    this->ui->networksTable->setItem(row, 6, new QTableWidgetItem(linkStatus));
    this->ui->networksTable->setItem(row, 7, new QTableWidgetItem(macInfo));
    this->ui->networksTable->setItem(row, 8, new QTableWidgetItem(mtuInfo));
    this->ui->networksTable->setItem(row, 9, new QTableWidgetItem(sriovInfo));
}

void NetworkTabPage::populateIPConfigForHost()
{
    const TableClipboardUtils::SortState sortState = TableClipboardUtils::CaptureSortState(this->ui->ipConfigTable);
    this->ui->ipConfigTable->setSortingEnabled(false);

    this->ui->ipConfigTable->setRowCount(0);

    QSharedPointer<Host> host = qSharedPointerDynamicCast<Host>(this->m_object);
    if (!host)
    {
        TableClipboardUtils::RestoreSortState(this->ui->ipConfigTable, sortState, 0, Qt::AscendingOrder);
        return;
    }

    this->addIPConfigRowsForHost(host);
    TableClipboardUtils::RestoreSortState(this->ui->ipConfigTable, sortState, 0, Qt::AscendingOrder);
}

void NetworkTabPage::populateIPConfigForPool()
{
    const TableClipboardUtils::SortState sortState = TableClipboardUtils::CaptureSortState(this->ui->ipConfigTable);
    this->ui->ipConfigTable->setSortingEnabled(false);

    this->ui->ipConfigTable->setRowCount(0);

    QSharedPointer<Pool> pool = qSharedPointerDynamicCast<Pool>(this->m_object);
    if (!pool)
    {
        TableClipboardUtils::RestoreSortState(this->ui->ipConfigTable, sortState, 0, Qt::AscendingOrder);
        return;
    }

    // For pools, show management interfaces from all hosts
    QList<QSharedPointer<Host>> hosts = pool->GetHosts();
    for (const QSharedPointer<Host>& host : hosts)
    {
        this->addIPConfigRowsForHost(host);
    }

    TableClipboardUtils::RestoreSortState(this->ui->ipConfigTable, sortState, 0, Qt::AscendingOrder);
}

void NetworkTabPage::addIPConfigRowsForHost(const QSharedPointer<Host>& host)
{
    if (!host || !host->IsValid())
        return;

    QList<QSharedPointer<PIF>> pifs = host->GetPIFs();
    QList<QSharedPointer<PIF>> managementPIFs;

    for (const QSharedPointer<PIF>& pif : pifs)
    {
        if (!pif || !pif->IsValid())
            continue;

        const bool isManagement = pif->Management();
        const QVariantMap otherConfig = pif->GetOtherConfig();
        const bool hasManagementPurpose = otherConfig.contains("management_purpose");

        if (isManagement || hasManagementPurpose)
            managementPIFs.append(pif);
    }

    std::sort(managementPIFs.begin(), managementPIFs.end(),
              [](const QSharedPointer<PIF>& a, const QSharedPointer<PIF>& b)
              {
                  const bool aIsPrimary = a->Management();
                  const bool bIsPrimary = b->Management();
                  if (aIsPrimary != bIsPrimary)
                      return aIsPrimary;
                  return a->GetDevice() < b->GetDevice();
              });

    for (const QSharedPointer<PIF>& pif : managementPIFs)
        this->addIPConfigRow(pif, host);
}

void NetworkTabPage::addIPConfigRow(const QSharedPointer<PIF>& pif, const QSharedPointer<Host>& host)
{
    if (!this->m_connection || !this->m_connection->GetCache())
        return;

    if (!pif || !pif->IsValid())
        return;

    int row = this->ui->ipConfigTable->rowCount();
    this->ui->ipConfigTable->insertRow(row);

    QString pifRef = pif->OpaqueRef();

    // Server name
    QString hostName = "Unknown";
    if (host && host->IsValid())
    {
        hostName = host->GetName();
    } else
    {
        QSharedPointer<Host> resolvedHost = pif->GetHost();
        if (resolvedHost && resolvedHost->IsValid())
            hostName = resolvedHost->GetName();
    }

    // Interface (Management or other purpose)
    QString interfaceType;
    bool isManagement = pif->Management();
    if (isManagement)
    {
        interfaceType = "Management";
    } else
    {
        QVariantMap otherConfig = pif->GetOtherConfig();
        interfaceType = otherConfig.value("management_purpose", "Unknown").toString();
    }

    // Network name
    QString networkName = "-";
    QSharedPointer<Network> network = pif->GetNetwork();
    if (network && network->IsValid())
        networkName = network->GetName();

    // NIC (C# PIF.Name() formatting)
    QString nicName = pif->GetName();

    // IP Setup (DHCP or Static)
    QString ipMode = pif->IpConfigurationMode();
    QString ipSetup = ipMode;
    if (ipMode.compare("DHCP", Qt::CaseInsensitive) == 0)
        ipSetup = "DHCP";
    else if (ipMode.compare("Static", Qt::CaseInsensitive) == 0)
        ipSetup = "Static";
    else if (ipMode.compare("None", Qt::CaseInsensitive) == 0)
        ipSetup = "None";

    // IP Address
    QString ipAddress = pif->IP();

    // Subnet mask
    QString netmask = pif->Netmask();

    // Gateway
    QString gateway = pif->Gateway();

    // DNS
    QString dns = pif->DNS();

    // Create items and store PIF ref in first column as user data
    QTableWidgetItem* hostNameItem = new QTableWidgetItem(hostName);
    hostNameItem->setData(Qt::UserRole, pifRef); // Store PIF ref for later use

    this->ui->ipConfigTable->setItem(row, 0, hostNameItem);
    // Column 1: Icon (C# uses Images.GetImage16For(pif))
    QTableWidgetItem* iconItem = new QTableWidgetItem();
    iconItem->setIcon(IconManager::instance().GetIconForPIF(pif.data()));
    this->ui->ipConfigTable->setItem(row, 1, iconItem);
    this->ui->ipConfigTable->setItem(row, 2, new QTableWidgetItem(interfaceType));
    this->ui->ipConfigTable->setItem(row, 3, new QTableWidgetItem(networkName));
    this->ui->ipConfigTable->setItem(row, 4, new QTableWidgetItem(nicName));
    this->ui->ipConfigTable->setItem(row, 5, new QTableWidgetItem(ipSetup));
    this->ui->ipConfigTable->setItem(row, 6, new QTableWidgetItem(ipAddress));
    this->ui->ipConfigTable->setItem(row, 7, new QTableWidgetItem(netmask));
    this->ui->ipConfigTable->setItem(row, 8, new QTableWidgetItem(gateway));
    this->ui->ipConfigTable->setItem(row, 9, new QTableWidgetItem(dns));
}

void NetworkTabPage::onConfigureClicked()
{
    if (!this->m_object)
        return;

    // Without a selected interface the dialog opens on the management interface
    QSharedPointer<PIF> pif = this->m_object->GetCache()->ResolveObject<PIF>(this->getSelectedPifRef());

    QSharedPointer<Pool> pool = qSharedPointerDynamicCast<Pool>(this->m_object);
    QSharedPointer<Host> host = qSharedPointerDynamicCast<Host>(this->m_object);
    if (!host && pool)
        host = pool->GetMasterHost();
    if (!host || !host->IsValid())
        return;
    // A pool of one server is configured like that server, without a range of addresses
    if (pool && pool->GetHosts().size() <= 1)
        pool.clear();

    NetworkingPropertiesDialog dialog(host, pool, pif, this);
    if (dialog.exec() == QDialog::Accepted)
    {
        // Refresh the IP configuration display after changes
        if (this->m_object->GetObjectType() == XenObjectType::Pool)
            this->populateIPConfigForPool();
        else
            this->populateIPConfigForHost();
    }
}

void NetworkTabPage::onNetworksTableDoubleClicked(QTableWidgetItem* item)
{
    if (!item || !this->canEnterPropertiesWindow)
        return;
    this->ui->networksTable->setCurrentItem(item);
    this->onEditNetwork();
}

void NetworkTabPage::onIpConfigTableDoubleClicked(QTableWidgetItem* item)
{
    if (!item || !this->ui->configureButton->isEnabled())
        return;
    this->onConfigureClicked();
}

QString NetworkTabPage::getSelectedNetworkRef() const
{
    QList<QTableWidgetItem*> selectedItems = this->ui->networksTable->selectedItems();
    if (selectedItems.isEmpty())
        return QString();

    int row = this->ui->networksTable->currentRow();
    if (row < 0 || row >= this->ui->networksTable->rowCount())
        return QString();

    // Network ref is stored as user data in the first column
    QTableWidgetItem* item = this->ui->networksTable->item(row, 0);
    if (!item)
        return QString();

    return item->data(Qt::UserRole).toString();
}

QString NetworkTabPage::getSelectedPifRef() const
{
    QList<QTableWidgetItem*> selectedItems = this->ui->ipConfigTable->selectedItems();
    if (selectedItems.isEmpty())
        return QString();

    int row = this->ui->ipConfigTable->currentRow();
    if (row < 0 || row >= this->ui->ipConfigTable->rowCount())
        return QString();

    // PIF ref is stored as user data in the first column
    QTableWidgetItem* item = this->ui->ipConfigTable->item(row, 0);
    if (!item)
        return QString();

    return item->data(Qt::UserRole).toString();
}

void NetworkTabPage::showNetworksContextMenu(const QPoint& pos)
{
    if (!this->m_object)
        return;

    QPoint globalPos = this->ui->networksTable->mapToGlobal(pos);

    // Get item at position
    QTableWidgetItem* item = this->ui->networksTable->itemAt(pos);

    QMenu contextMenu;

    // Build "Copy" submenu for VM VIF rows
    if (item && this->m_object->GetObjectType() == XenObjectType::VM)
    {
        int row = item->row();

        // Gather all visible cell texts for "All"
        QStringList allTexts;
        for (int col = 1; col < this->ui->networksTable->columnCount(); ++col)
        {
            QTableWidgetItem* cellItem = this->ui->networksTable->item(row, col);
            if (cellItem && !cellItem->text().isEmpty())
                allTexts.append(cellItem->text());
        }

        // Get individual field values
        QTableWidgetItem* macItem = this->ui->networksTable->item(row, 2);
        QTableWidgetItem* networkItem = this->ui->networksTable->item(row, 4);
        QString macText = macItem ? macItem->text() : QString();
        QString networkText = networkItem ? networkItem->text() : QString();

        // Collect IP addresses from guest metrics for the selected VIF
        QStringList ipAddresses;
        QSharedPointer<VIF> vif = this->getSelectedVif();
        if (vif && vif->IsValid())
            ipAddresses = this->collectVifIPAddresses(vif);

        QMenu* copyMenu = contextMenu.addMenu(tr("Copy"));

        // "All" - copies all visible fields joined
        QAction* copyAllAction = copyMenu->addAction(tr("All"));
        connect(copyAllAction, &QAction::triggered, this, [this, allTexts]() { this->copyTextToClipboard(allTexts.join(", ")); });

        // "MAC"
        QAction* copyMacAction = copyMenu->addAction(tr("MAC"));
        copyMacAction->setEnabled(!macText.isEmpty());
        connect(copyMacAction, &QAction::triggered, this, [this, macText]() { this->copyTextToClipboard(macText); });

        // "Network"
        QAction* copyNetworkAction = copyMenu->addAction(tr("Network"));
        copyNetworkAction->setEnabled(!networkText.isEmpty());
        connect(copyNetworkAction, &QAction::triggered, this, [this, networkText]() { this->copyTextToClipboard(networkText); });

        // "IP Address" submenu
        QMenu* ipMenu = copyMenu->addMenu(tr("IP Address"));
        if (ipAddresses.isEmpty())
        {
            QAction* noIpAction = ipMenu->addAction(tr("(none)"));
            noIpAction->setEnabled(false);
        } else
        {
            // "All" - copies all IPs joined
            QAction* copyAllIpAction = ipMenu->addAction(tr("All"));
            connect(copyAllIpAction, &QAction::triggered, this, [this, ipAddresses]() { this->copyTextToClipboard(ipAddresses.join(", ")); });

            ipMenu->addSeparator();

            // Individual IP addresses
            for (const QString& ip : ipAddresses)
            {
                QAction* ipAction = ipMenu->addAction(ip);
                connect(ipAction, &QAction::triggered, this, [this, ip]() { this->copyTextToClipboard(ip); });
            }
        }
    } else if (item && !item->text().isEmpty())
    {
        // Non-VM mode (Host/Pool): copy the clicked cell's text directly
        QString cellText = item->text();
        QAction* copyAction = contextMenu.addAction(tr("Copy"));
        connect(copyAction, &QAction::triggered, this, [this, cellText]() { this->copyTextToClipboard(cellText); });
    }

    if (this->ui->networksTable->rowCount() > 0)
    {
        QAction* copyCsvAction = contextMenu.addAction(tr("Copy to CSV"));
        connect(copyCsvAction, &QAction::triggered, this, [this]()
        {
            TableClipboardUtils::CopyTableCsvToClipboard(this->ui->networksTable);
        });
    }

    // Add separator before add/edit/remove actions
    if (!contextMenu.actions().isEmpty())
        contextMenu.addSeparator();

    // For VMs: Add/Edit/Remove VIF actions
    // For Host/Pool: Add/Edit/Remove Network actions
    if (this->m_object->GetObjectType() == XenObjectType::VM)
    {
        // VM-specific actions (VIF management)
        QAction* addAction = contextMenu.addAction(tr("Add Interface..."));
        connect(addAction, &QAction::triggered, this, &NetworkTabPage::onAddNetwork);

        // Only enable edit/remove if an interface is selected
        if (item)
        {
            QAction* propertiesAction = contextMenu.addAction(tr("Properties..."));
            connect(propertiesAction, &QAction::triggered, this, &NetworkTabPage::onEditNetwork);

            QAction* removeAction = contextMenu.addAction(tr("Remove Interface"));
            connect(removeAction, &QAction::triggered, this, &NetworkTabPage::onRemoveNetwork);
        }
    } else if (this->m_object->GetObjectType() == XenObjectType::Host || this->m_object->GetObjectType() == XenObjectType::Pool)
    {
        // Host/Pool-specific actions (Network management)
        QAction* addAction = contextMenu.addAction(tr("Add Network..."));
        connect(addAction, &QAction::triggered, this, &NetworkTabPage::onAddNetwork);

        const QSharedPointer<Network> network = this->getSelectedNetwork();
        if (this->canEditNetwork(network))
        {
            QAction* propertiesAction = contextMenu.addAction(tr("Properties..."));
            connect(propertiesAction, &QAction::triggered, this, &NetworkTabPage::onEditNetwork);
        }
        if (this->canRemoveNetwork(network))
        {
            QAction* removeAction = contextMenu.addAction(tr("Remove Network"));
            connect(removeAction, &QAction::triggered, this, &NetworkTabPage::onRemoveNetwork);
        }
    }

    contextMenu.exec(globalPos);
}

void NetworkTabPage::showIPConfigContextMenu(const QPoint& pos)
{
    QPoint globalPos = this->ui->ipConfigTable->mapToGlobal(pos);

    // Get item at position
    QTableWidgetItem* item = this->ui->ipConfigTable->itemAt(pos);

    QMenu contextMenu;

    // Always add "Copy" if there's an item
    if (item && !item->text().isEmpty())
    {
        QString cellText = item->text();
        QAction* copyAction = contextMenu.addAction(tr("Copy"));
        connect(copyAction, &QAction::triggered, this, [this, cellText]() { this->copyTextToClipboard(cellText); });
    }

    if (this->ui->ipConfigTable->rowCount() > 0)
    {
        QAction* copyCsvAction = contextMenu.addAction(tr("Copy to CSV"));
        connect(copyCsvAction, &QAction::triggered, this, [this]()
        {
            TableClipboardUtils::CopyTableCsvToClipboard(this->ui->ipConfigTable);
        });
    }

    if (!contextMenu.actions().isEmpty())
        contextMenu.addSeparator();

    // Add "Configure" action
    QAction* configureAction = contextMenu.addAction(tr("Configure..."));
    configureAction->setEnabled(this->ui->configureButton->isEnabled());
    connect(configureAction, &QAction::triggered, this, &NetworkTabPage::onConfigureClicked);

    contextMenu.exec(globalPos);
}

void NetworkTabPage::copyTextToClipboard(const QString& text)
{
    if (!text.isEmpty())
        QApplication::clipboard()->setText(text);
}

QStringList NetworkTabPage::collectVifIPAddresses(const QSharedPointer<VIF>& vif) const
{
    QStringList result;

    if (!vif || !vif->IsValid())
        return result;

    // Get the VM that owns this VIF
    QSharedPointer<VM> vm = vif->GetVM();
    if (!vm || !vm->IsValid())
        return result;

    // Resolve guest metrics to get network info (IP addresses)
    QString guestMetricsRef = vm->GetGuestMetricsRef();
    if (guestMetricsRef.isEmpty() || guestMetricsRef == XENOBJECT_NULL)
        return result;

    XenCache* cache = vm->GetCache();
    if (!cache)
        return result;

    QSharedPointer<VMGuestMetrics> guestMetrics = cache->ResolveObject<VMGuestMetrics>(guestMetricsRef);
    if (!guestMetrics || !guestMetrics->IsValid())
        return result;

    QVariantMap networks = guestMetrics->GetNetworks();
    if (networks.isEmpty())
        return result;

    // Look for keys like "<device>/ip", "<device>/ipv4/0", "<device>/ipv6/0", etc.
    QString device = vif->GetDevice();
    QString devicePrefix = device + "/";

    for (auto it = networks.constBegin(); it != networks.constEnd(); ++it)
    {
        const QString& key = it.key();
        if (key.startsWith(devicePrefix) && key.contains("/ip"))
        {
            QString ip = it.value().toString();
            if (!ip.isEmpty())
                result.append(ip);
        }
    }

    return Misc::Deduplicate(result);
}

void NetworkTabPage::copyToClipboard()
{
    // Determine which table has focus
    QTableWidget* activeTable = nullptr;

    if (this->ui->networksTable->hasFocus() || !this->ui->networksTable->selectedItems().isEmpty())
    {
        activeTable = this->ui->networksTable;
    } else if (this->ui->ipConfigTable->hasFocus() || !this->ui->ipConfigTable->selectedItems().isEmpty())
    {
        activeTable = this->ui->ipConfigTable;
    }

    if (!activeTable)
        return;

    QList<QTableWidgetItem*> selectedItems = activeTable->selectedItems();
    if (selectedItems.isEmpty())
        return;

    // Find the first selected item with non-empty text
    // (skip icon columns which have no text)
    for (QTableWidgetItem* selectedItem : selectedItems)
    {
        if (selectedItem && !selectedItem->text().isEmpty())
        {
            QApplication::clipboard()->setText(selectedItem->text());
            return;
        }
    }
}

void NetworkTabPage::onNetworksTableSelectionChanged()
{
    // Match C# UpdateEnablement() - update button states based on selection
    this->updateButtonStates();
}

void NetworkTabPage::onAddNetwork()
{
    // Match C# NetworkList::AddNetworkButton_Click

    if (!this->m_object || !this->m_object->IsConnected())
    {
        QMessageBox::warning(this, tr("Not Connected"), tr("Not connected to XenServer, or invalid object selected"));
        return;
    }

    if (this->m_object->GetObjectType() == XenObjectType::VM)
    {
        // C#: For VMs, check MaxVIFsAllowed() then show VIFDialog
        QSharedPointer<VM> vmForLimit = qSharedPointerDynamicCast<VM>(this->m_object);
        if (vmForLimit && this->ui->networksTable->rowCount() >= vmForLimit->MaxVIFsAllowed())
        {
            QMessageBox::critical(this, FriendlyErrorNames::getString("VIFS_MAX_ALLOWED_TITLE"),
                                  FriendlyErrorNames::getString("VIFS_MAX_ALLOWED"));
            return;
        }

        // Find next available device ID
        int deviceId = 0;
        QSet<int> usedDevices;
        for (int row = 0; row < this->ui->networksTable->rowCount(); ++row)
        {
            QTableWidgetItem* item = this->ui->networksTable->item(row, 0);
            if (item)
            {
                int device = item->text().toInt();
                usedDevices.insert(device);
            }
        }

        while (usedDevices.contains(deviceId))
            deviceId++;

        QSharedPointer<VM> vm = qSharedPointerDynamicCast<VM>(this->m_object);
        if (!vm || !vm->IsValid())
            return;

        // Show VIFDialog
        VIFDialog dialog(vm, deviceId, this);
        if (dialog.exec() == QDialog::Accepted)
        {
            QVariantMap vifSettings = dialog.getVifSettings();

            // Create VIF using CreateVIFAction
            CreateVIFAction* action = new CreateVIFAction(this->m_connection, this->m_object->OpaqueRef(), vifSettings);

            // Matches C# NetworkList.cs createVIFAction_Completed (line 539)
            connect(action, &CreateVIFAction::completed, this, [this, action]()
            {
                if (action->GetState() == AsyncOperation::OperationState::Completed)
                {
                    // Check if reboot is required for hot-plug (matches C# line 544)
                    if (action->rebootRequired())
                    {
                        QMessageBox::information(this, tr("Virtual Network Device Changes"), tr("The virtual network device changes will take effect when you shut down and then restart the VM."));
                    }

                    //qDebug() << "VIF created successfully";
                    // Refresh the tab to show new VIF
                    this->refreshContent();
                }
                action->deleteLater();
            });

            connect(action, &CreateVIFAction::failed, this, [this, action](const QString& error)
            {
                QMessageBox::critical(this, tr("Create VIF Failed"), tr("Failed to create network interface.\n\nError: %1").arg(error));
                action->deleteLater();
            });
            connect(action, &CreateVIFAction::cancelled, action, &QObject::deleteLater);

            // Show progress dialog
            ActionProgressDialog* progressDialog = new ActionProgressDialog(action, this);
            progressDialog->setAttribute(Qt::WA_DeleteOnClose);
            progressDialog->show();

            // Start the action
            action->RunAsync();
        }
    } else
    {
        QSharedPointer<Pool> pool;
        QSharedPointer<Host> host;
        if (this->m_object->GetObjectType() == XenObjectType::Pool)
        {
            pool = qSharedPointerDynamicCast<Pool>(this->m_object);
            host = pool ? pool->GetMasterHost() : QSharedPointer<Host>();
        } else if (this->m_object->GetObjectType() == XenObjectType::Host)
        {
            host = qSharedPointerDynamicCast<Host>(this->m_object);
        }

        NewNetworkWizard wizard(this->m_connection, pool, host, this);
        if (wizard.exec() == QDialog::Accepted)
            this->refreshContent();
    }
}

void NetworkTabPage::onEditNetwork()
{
    // Match C# NetworkList::EditNetworkButton_Click

    if (!this->m_object)
        return;

    if (this->m_object->GetObjectType() == XenObjectType::VM)
    {
        // C#: launchVmNetworkSettingsDialog() - opens VIFDialog
        QString vifRef = getSelectedVifRef();
        if (vifRef.isEmpty())
            return;

        QSharedPointer<VIF> vif = this->m_connection && this->m_connection->GetCache()
            ? this->m_connection->GetCache()->ResolveObject<VIF>(XenObjectType::VIF, vifRef)
            : QSharedPointer<VIF>();
        if (!vif || !vif->IsValid())
            return;

        // Show VIFDialog for editing
        VIFDialog dialog(vif, this);
        if (dialog.exec() == QDialog::Accepted && dialog.hasChanges())
        {
            QVariantMap newSettings = dialog.getVifSettings();

            // Update VIF using UpdateVIFAction
            UpdateVIFAction* action = new UpdateVIFAction(this->m_connection, this->m_object->OpaqueRef(), vifRef, newSettings);

            connect(action, &UpdateVIFAction::completed, this, [this, action]()
            {
                if (action->GetState() == AsyncOperation::OperationState::Completed)
                {
                    qDebug() << "VIF updated successfully";
                    // Refresh the tab to show updated VIF
                    this->refreshContent();
                }
                action->deleteLater();
            });

            connect(action, &UpdateVIFAction::failed, this, [this, action](const QString& error)
            {
                QMessageBox::critical(this, tr("Update VIF Failed"), tr("Failed to update network interface.\n\nError: %1").arg(error));
                action->deleteLater();
            });
            connect(action, &UpdateVIFAction::cancelled, action, &QObject::deleteLater);

            // Show progress dialog
            ActionProgressDialog* progressDialog = new ActionProgressDialog(action, this);
            progressDialog->setAttribute(Qt::WA_DeleteOnClose);
            progressDialog->show();

            // Start the action
            action->RunAsync();
        }
    } else
    {
        // C#: launchHostOrPoolNetworkSettingsDialog()
        if (!this->m_connection)
            return;

        QSharedPointer<Network> network = this->m_connection->GetCache()->ResolveObject<Network>(this->getSelectedNetworkRef());

        if (!network)
            return;

        // Launch network properties dialog
        NetworkPropertiesDialog dialog(network, this);

        if (dialog.exec() == QDialog::Accepted)
        {
            // Network properties were updated
            qDebug() << "Network properties updated for:" << network->GetName();

            // Refresh the network list
            this->refreshContent();
        }
    }
}

void NetworkTabPage::onRemoveNetwork()
{
    // Match C# NetworkList::RemoveNetworkButton_Click

    if (!this->m_object)
        return;

    if (this->m_object->GetObjectType() == XenObjectType::VM)
    {
        // C#: Use DeleteVIFAction for VMs
        QSharedPointer<VIF> vif = getSelectedVif();
        if (!vif || !vif->IsValid())
            return;

        QString vifRef = vif->OpaqueRef();
        QString device = vif->GetDevice();
        QString networkName = "-";

        // Get network name
        QSharedPointer<Network> network = vif->GetNetwork();
        if (network && network->IsValid())
            networkName = network->GetName();

        // C#: Show confirmation dialog, then use DeleteVIFAction
        int ret = QMessageBox::question(this, tr("Remove Network Interface"), tr("Are you sure you want to remove network interface %1 (%2)?").arg(device, networkName), QMessageBox::Yes | QMessageBox::No);

        if (ret == QMessageBox::Yes)
        {
            // Use DeleteVIFAction (matches C# DeleteVIFAction)
            DeleteVIFAction* action = new DeleteVIFAction(this->m_connection, vifRef, this);

            connect(action, &DeleteVIFAction::completed, this, [this, action]() {
                if (action->GetState() == AsyncOperation::OperationState::Completed)
                {
                    qDebug() << "VIF deleted successfully";
                    // Refresh the tab to show updated VIF list
                    this->refreshContent();
                }
                action->deleteLater();
            });

            connect(action, &DeleteVIFAction::failed, this, [this, action](const QString& error) {
                QMessageBox::critical(this, tr("Delete VIF Failed"), tr("Failed to delete network interface. Error: %1").arg(error));
                action->deleteLater();
            });
            connect(action, &DeleteVIFAction::cancelled, action, &QObject::deleteLater);

            // Show progress dialog
            ActionProgressDialog* progressDialog = new ActionProgressDialog(action, this);
            progressDialog->setAttribute(Qt::WA_DeleteOnClose);
            progressDialog->show();

            // Start the action
            action->RunAsync();
        }
    } else
    {
        // C#: Use NetworkAction for hosts/pools, and DestroyBondCommand for bond networks
        const QSharedPointer<Network> network = this->getSelectedNetwork();
        if (!this->canRemoveNetwork(network))
            return;

        if (network->IsBond())
        {
            auto* destroyBondCommand = new DestroyBondCommand(MainWindow::instance(), network, this);
            destroyBondCommand->Run();
            return;
        }

        // Confirm removal
        QMessageBox::StandardButton reply = QMessageBox::question(
            this,
            tr("Remove Network"),
            tr("Are you sure you want to remove the network '%1'? This action cannot be undone.")
                .arg(network->GetName()),
            QMessageBox::Yes | QMessageBox::No);

        // The network can have got a NIC in the meantime, which removing it would make the servers forget
        if (reply == QMessageBox::Yes && this->canRemoveNetwork(network))
        {
            NetworkAction* action = new NetworkAction(network, false, this);
            connect(action, &NetworkAction::completed, this, [this, action]() {
                if (action->GetState() == AsyncOperation::OperationState::Completed)
                    this->refreshContent();
                action->deleteLater();
            });
            connect(action, &NetworkAction::failed, this, [this, action](const QString& error) {
                QMessageBox::critical(this, tr("Remove Network"), tr("Failed to remove network. Error: %1").arg(error));
                action->deleteLater();
            });
            connect(action, &NetworkAction::cancelled, action, &QObject::deleteLater);

            ActionProgressDialog* progressDialog = new ActionProgressDialog(action, this);
            progressDialog->setAttribute(Qt::WA_DeleteOnClose);
            progressDialog->show();
            action->RunAsync();
        }
    }
}

void NetworkTabPage::onActivateToggle()
{
    // Match C# NetworkList::buttonActivateToggle_Click

    if (!this->m_object)
        return;

    if (this->m_object->GetObjectType() != XenObjectType::VM)
        return;

    QSharedPointer<VIF> vif = getSelectedVif();
    if (!vif || !vif->IsValid())
        return;

    QString vifRef = vif->OpaqueRef();
    bool currentlyAttached = vif->IsCurrentlyAttached();

    if (currentlyAttached)
    {
        // C#: Use UnplugVIFAction to deactivate (unplug) VIF
        UnplugVIFAction* action = new UnplugVIFAction(this->m_connection, vifRef, this);

        connect(action, &UnplugVIFAction::completed, this, [this, action]()
        {
            if (action->GetState() == AsyncOperation::OperationState::Completed)
            {
                qDebug() << "VIF unplugged successfully";
                // Refresh the tab to show updated VIF status
                this->refreshContent();
            }
            action->deleteLater();
        });

        connect(action, &UnplugVIFAction::failed, this, [this, action](const QString& error)
        {
            QMessageBox::critical(this, tr("Unplug VIF Failed"), tr("Failed to deactivate network interface.\n\nError: %1").arg(error));
            action->deleteLater();
        });
        connect(action, &UnplugVIFAction::cancelled, action, &QObject::deleteLater);

        // Show progress dialog
        ActionProgressDialog* progressDialog = new ActionProgressDialog(action, this);
        progressDialog->setAttribute(Qt::WA_DeleteOnClose);
        progressDialog->show();

        // Start the action
        action->RunAsync();
    } else
    {
        // C#: Use PlugVIFAction to activate (plug) VIF
        PlugVIFAction* action = new PlugVIFAction(this->m_connection, vifRef, this);

        connect(action, &PlugVIFAction::completed, this, [this, action]()
        {
            if (action->GetState() == AsyncOperation::OperationState::Completed)
            {
                qDebug() << "VIF plugged successfully";
                // Refresh the tab to show updated VIF status
                this->refreshContent();
            }
            action->deleteLater();
        });

        connect(action, &PlugVIFAction::failed, this, [this, action](const QString& error) {
            QMessageBox::critical(this, tr("Plug VIF Failed"), tr("Failed to activate network interface.\n\nError: %1").arg(error));
            action->deleteLater();
        });
        connect(action, &PlugVIFAction::cancelled, action, &QObject::deleteLater);

        // Show progress dialog
        ActionProgressDialog* progressDialog = new ActionProgressDialog(action, this);
        progressDialog->setAttribute(Qt::WA_DeleteOnClose);
        progressDialog->show();

        // Start the action
        action->RunAsync();
    }
}

void NetworkTabPage::onNetworksDataUpdated(const QVariantList& networks)
{
    Q_UNUSED(networks);

    // Networks data has been updated - refresh the UI
    //qDebug() << "NetworkTabPage::onNetworksDataUpdated - Refreshing UI with" << networks.size() << "networks";
    this->refreshContent();
}

void NetworkTabPage::onCacheObjectChanged(XenConnection* connection, XenObjectType type, const QString& ref)
{
    Q_ASSERT(this->m_connection == connection);

    if (this->m_connection != connection)
        return;

    Q_UNUSED(ref);

    if (type == XenObjectType::Network || type == XenObjectType::PIF || type == XenObjectType::VIF ||
        type == XenObjectType::Bond || type == XenObjectType::NetworkSriov || type == XenObjectType::PIFMetrics)
    {
        this->refreshContent();
    } else if (type == XenObjectType::Pool)
    {
        this->updateConfigureButton(); // HA may have been turned on or off
    }
}

void NetworkTabPage::onCacheObjectRemoved(XenConnection* connection, XenObjectType type, const QString& ref)
{
    Q_ASSERT(this->m_connection == connection);

    if (this->m_connection != connection)
        return;

    Q_UNUSED(ref);

    if (type == XenObjectType::Network || type == XenObjectType::PIF || type == XenObjectType::VIF ||
        type == XenObjectType::Bond || type == XenObjectType::NetworkSriov || type == XenObjectType::PIFMetrics)
    {
        this->refreshContent();
    }
}

void NetworkTabPage::onCacheBulkUpdateComplete(XenObjectType type, int count)
{
    Q_UNUSED(count);

    if (type == XenObjectType::Network || type == XenObjectType::PIF || type == XenObjectType::VIF ||
        type == XenObjectType::Bond || type == XenObjectType::NetworkSriov || type == XenObjectType::PIFMetrics)
    {
        this->refreshContent();
    }
}

// ===== Button Handlers (matches C# NetworkList button handlers) =====

QString NetworkTabPage::getSelectedVifRef() const
{
    QList<QTableWidgetItem*> items = this->ui->networksTable->selectedItems();
    if (items.isEmpty())
        return QString();

    int row = items.first()->row();
    // Store VIF ref as hidden data in first column
    QTableWidgetItem* item = this->ui->networksTable->item(row, 0);
    if (item)
        return item->data(Qt::UserRole).toString();

    return QString();
}

QSharedPointer<VIF> NetworkTabPage::getSelectedVif() const
{
    if (!this->m_object)
        return QSharedPointer<VIF>();

    return this->m_object->GetCache()->ResolveObject<VIF>(this->getSelectedVifRef());
}

void NetworkTabPage::updateButtonStates()
{
    // Match C# NetworkList::UpdateEnablement()

    if (!this->m_object)
        return;

    if (this->m_object->GetObjectType() == XenObjectType::VM)
    {
        QSharedPointer<VIF> vif = this->getSelectedVif();
        bool hasSelection = !vif.isNull() && vif->IsValid();
        bool locked = hasSelection && vif->IsLocked();

        this->ui->addButton->setEnabled(!locked);

        if (hasSelection)
        {
            bool currentlyAttached = vif->IsCurrentlyAttached();
            QStringList allowedOps = vif->AllowedOperations();

            // Check if unplug or plug is allowed
            bool canUnplug = false;
            bool canPlug = false;
            for (const QString& opStr : allowedOps)
            {
                if (opStr == "unplug")
                    canUnplug = true;
                if (opStr == "plug")
                    canPlug = true;
            }

            // C#: RemoveNetworkButton.Enabled = !locked && (vif.allowed_operations.Contains(vif_operations.unplug) || !vif.currently_attached);
            this->ui->removeButton->setEnabled(!locked && (canUnplug || !currentlyAttached));
            this->canEnterPropertiesWindow = !locked && (canUnplug || !currentlyAttached);
            this->ui->propertiesButton->setEnabled(this->canEnterPropertiesWindow);

            // C#: buttonActivateToggle.Enabled = !locked && (currently_attached && canUnplug || !currently_attached && canPlug)
            this->ui->activateButton->setEnabled(!locked && ((currentlyAttached && canUnplug) || (!currentlyAttached && canPlug)));

            // Update button text based on state
            this->ui->activateButton->setText(currentlyAttached ? tr("Deacti&vate") : tr("Acti&vate"));
        } else
        {
            this->ui->removeButton->setEnabled(false);
            this->ui->propertiesButton->setEnabled(false);
            this->ui->activateButton->setEnabled(false);
        }

        // Show/hide activate button for VMs only
        this->ui->activateButton->setVisible(true);
        this->ui->separator->setVisible(true);
    } else
    {
        // For hosts/pools - hide activate button
        this->ui->activateButton->setVisible(false);
        this->ui->separator->setVisible(false);

        const QSharedPointer<Network> network = this->getSelectedNetwork();
        this->ui->addButton->setEnabled(!this->m_object->IsLocked());
        this->ui->removeButton->setEnabled(this->canRemoveNetwork(network));
        this->ui->removeButton->setToolTip(network && network->HasPhysicalNonBondNIC()
                                               ? tr("This network cannot be removed because it is a physical device") : QString());
        this->canEnterPropertiesWindow = this->canEditNetwork(network);
        this->ui->propertiesButton->setEnabled(this->canEnterPropertiesWindow);
    }
}

void NetworkTabPage::updateConfigureButton()
{
    // Matches C# NetworkPage.XenObject: it doesn't depend on the selection, but HA has to be off
    const QSharedPointer<Pool> pool = this->m_object ? this->m_object->GetCache()->GetPoolOfOne() : QSharedPointer<Pool>();
    const bool haEnabled = pool && pool->HAEnabled();
    this->ui->configureButton->setEnabled(!haEnabled && this->ui->ipConfigTable->rowCount() > 0);
    this->ui->configureButton->setToolTip(haEnabled ? tr("Disable HA if you want to configure IP addresses.") : QString());
}

QSharedPointer<Network> NetworkTabPage::getSelectedNetwork() const
{
    const QString networkRef = this->getSelectedNetworkRef();
    if (networkRef.isEmpty() || !this->m_connection || !this->m_connection->GetCache())
        return QSharedPointer<Network>();
    return this->m_connection->GetCache()->ResolveObject<Network>(networkRef);
}

bool NetworkTabPage::canEditNetwork(const QSharedPointer<Network>& network) const
{
    return this->m_object && !this->m_object->IsLocked() && network && network->IsValid() && !network->IsLocked()
        && !network->IsMember() && !network->IsCreateInProgress() && !network->IsGuestInstallerNetwork();
}

bool NetworkTabPage::canRemoveNetwork(const QSharedPointer<Network>& network) const
{
    // Removing the network of a physical NIC would make every server forget that NIC
    return this->canEditNetwork(network) && !network->HasPhysicalNonBondNIC();
}

// ===== PIF/Network Helper Methods (matching C# XenAPI extension methods) =====

QString NetworkTabPage::getPifNetworkSriov(const QSharedPointer<PIF>& pif) const
{
    // Matches C# PIF.NetworkSriov()
    // Returns XenRef<Network_sriov> if this PIF has SR-IOV

    if (!pif || !this->m_connection || !this->m_connection->GetCache())
        return QString();

    // Check if this is an SR-IOV logical PIF
    QStringList sriovLogicalPifOf = pif->SriovLogicalPIFOfRefs();
    if (!sriovLogicalPifOf.isEmpty())
        return sriovLogicalPifOf.first();

    // Check if this is a VLAN on an SR-IOV network
    if (!pif->IsVLAN())
        return QString(); // Not a VLAN

    // Resolve VLAN to get tagged_PIF
    QString vlanMasterOf = pif->VLANMasterOfRef();
    if (vlanMasterOf.isEmpty())
        return QString();

    QSharedPointer<VLAN> vlan = this->m_connection->GetCache()->ResolveObject<VLAN>(vlanMasterOf);
    QSharedPointer<PIF> taggedPif = vlan ? vlan->GetTaggedPIF() : QSharedPointer<PIF>();

    if (!taggedPif || !taggedPif->IsValid())
        return QString();

    // Check if tagged PIF is SR-IOV logical PIF
    QStringList taggedSriovLogicalPifOf = taggedPif->SriovLogicalPIFOfRefs();
    if (!taggedSriovLogicalPifOf.isEmpty())
        return taggedSriovLogicalPifOf.first();

    return QString();
}
