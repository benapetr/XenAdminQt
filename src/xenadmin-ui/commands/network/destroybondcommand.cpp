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

#include "destroybondcommand.h"
#include "../../mainwindow.h"
#include "xenlib/xencache.h"
#include "xenlib/xen/actions/network/destroybondaction.h"
#include "xenlib/xen/network.h"
#include "xenlib/xen/pif.h"
#include "xenlib/xen/bond.h"
#include "xenlib/xen/pool.h"
#include <QPointer>
#include <QMessageBox>
#include <QPushButton>
#include <QDebug>

DestroyBondCommand::DestroyBondCommand(MainWindow* mainWindow, QObject* parent) : Command(mainWindow, parent)
{
}

DestroyBondCommand::DestroyBondCommand(MainWindow* mainWindow, const QSharedPointer<Network>& network, QObject* parent)
    : Command(mainWindow, parent)
{
    if (network)
        this->SetSelectionOverride(QList<QSharedPointer<XenObject>>{network});
}

bool DestroyBondCommand::CanRun() const
{
    QSharedPointer<Network> network = qSharedPointerDynamicCast<Network>(this->GetObject());
    if (!network)
        return false;

    // Can only destroy if this is a bonded network
    return this->isNetworkABond(network);
}

void DestroyBondCommand::Run()
{
    QSharedPointer<Network> network = qSharedPointerDynamicCast<Network>(this->GetObject());

    if (!network)
        return;

    QString bondRef = this->getBondRefFromNetwork(network);
    if (bondRef.isEmpty())
        return;

    QString bondName = this->getBondName(network);

    bool affectsPrimary = false;
    bool affectsSecondary = false;
    this->checkManagementImpact(network, affectsPrimary, affectsSecondary);

    // The management interface would move to a member of the bond, which can break the heartbeat of HA
    if (affectsPrimary && this->isHAEnabled())
    {
        QMessageBox::critical(MainWindow::instance(), tr("Delete Bond"),
                              tr("Can't delete '%1' while HA is enabled.\n\n"
                                 "A management interface exists on one of the bonded NICs. Deleting the bond could result in HA network "
                                 "heartbeat failure, so this action is not allowed while HA is on.\n\n"
                                 "To continue, disable HA, delete the bond, and then enable HA again.").arg(bondName));
        return;
    }

    QStringList message{tr("Are you sure that you want to delete '%1'?").arg(bondName)};
    if (affectsPrimary)
    {
        message << (affectsSecondary
                    ? tr("Deleting this bond will automatically transfer the management interface and the secondary interface on the bond to the first of the bonded members:")
                    : tr("Deleting this bond will automatically transfer the management interface on the bond to the first of the bonded members:"));
        message << tr("- Connections to the pool will temporarily be disturbed");
        if (affectsSecondary)
            message << tr("- Traffic through the secondary interface will be disrupted");
        message << tr("- If your network configuration is incorrect, the connection to the pool may be permanently lost, or pool members may be unable to contact each other.");
    } else if (affectsSecondary)
    {
        message << tr("Deleting this bond will disrupt traffic through the secondary interface on the bond while the interface is moved to the first of the bonded members.");
    }

    // Show confirmation dialog
    QMessageBox msgBox(MainWindow::instance());
    msgBox.setWindowTitle(tr("Delete Bond"));
    msgBox.setText(message.join("\n\n"));
    msgBox.setIcon(QMessageBox::Warning);
    msgBox.setStandardButtons(QMessageBox::Ok | QMessageBox::Cancel);
    msgBox.setDefaultButton(QMessageBox::Cancel);
    if (affectsPrimary)
        msgBox.button(QMessageBox::Ok)->setText(tr("&Delete bond anyway"));

    if (msgBox.exec() != QMessageBox::Ok)
        return;

    qDebug() << "DestroyBondCommand: Destroying bond" << bondName << "(" << bondRef << ")";

    XenConnection* connection = network->GetConnection();
    if (!connection || !connection->GetCache()->ResolveObject<Bond>(bondRef)) // Someone else can have deleted it in the meantime
        return;

    // Create and run destroy bond action
    DestroyBondAction* action = new DestroyBondAction(connection, bondRef, nullptr);

    QPointer<MainWindow> mainWindow = MainWindow::instance();
    if (!mainWindow)
    {
        action->deleteLater();
        return;
    }

    connect(action, &AsyncOperation::completed, mainWindow, [bondName, action, mainWindow]()
    {
        mainWindow->ShowStatusMessage(tr("Successfully deleted bond '%1'").arg(bondName), 5000);
        action->deleteLater();
    }, Qt::QueuedConnection);
    connect(action, &AsyncOperation::failed, mainWindow, [bondName, action, mainWindow](const QString& error)
    {
        QMessageBox::critical(mainWindow, tr("Delete Bond"), tr("Failed to delete bond '%1'.\n\n%2").arg(bondName, error));
        action->deleteLater();
    }, Qt::QueuedConnection);
    connect(action, &AsyncOperation::cancelled, action, &QObject::deleteLater);

    // Run action asynchronously
    action->RunAsync();
}

QString DestroyBondCommand::MenuText() const
{
    return "Delete Bond";
}

bool DestroyBondCommand::isNetworkABond(QSharedPointer<Network> network) const
{
    QList<QSharedPointer<PIF>> pifs = network->GetPIFs();
    if (pifs.isEmpty())
        return false;

    // Check if any PIF is a bond interface
    for (const QSharedPointer<PIF>& pif : pifs)
    {
        if (!pif || !pif->IsValid())
            continue;

        if (!pif->BondMasterOfRefs().isEmpty())
        {
            // This PIF is a bond interface
            return true;
        }
    }

    return false;
}

QString DestroyBondCommand::getBondRefFromNetwork(QSharedPointer<Network> network) const
{
    QList<QSharedPointer<PIF>> pifs = network->GetPIFs();
    if (pifs.isEmpty())
        return QString();

    // Find the first PIF that is a bond interface
    for (const QSharedPointer<PIF>& pif : pifs)
    {
        if (!pif || !pif->IsValid())
            continue;

        const QStringList bondMasterOf = pif->BondMasterOfRefs();
        if (!bondMasterOf.isEmpty())
        {
            // Return first bond reference
            return bondMasterOf.first();
        }
    }

    return QString();
}

void DestroyBondCommand::checkManagementImpact(const QSharedPointer<Network>& network,
                                               bool& affectsPrimary,
                                               bool& affectsSecondary) const
{
    affectsPrimary = false;
    affectsSecondary = false;

    if (!network)
        return;

    QList<QSharedPointer<PIF>> pifs = network->GetPIFs();
    if (pifs.isEmpty())
        return;

    if (!this->GetObject() || !this->GetObject()->GetConnection())
        return;

    // Check each PIF to see if it's a management interface
    for (const QSharedPointer<PIF>& pif : pifs)
    {
        if (!pif || !pif->IsValid())
            continue;

        if (pif->Management())
            affectsPrimary = true;
        else if (pif->IsSecondaryManagementInterface(true))
            affectsSecondary = true;
    }
}

bool DestroyBondCommand::isHAEnabled() const
{
    if (!this->GetObject() || !this->GetObject()->GetConnection())
        return false;

    XenCache* cache = this->GetObject()->GetConnection()->GetCache();
    if (!cache)
        return false;

    QSharedPointer<Pool> pool = cache->GetPoolOfOne();
    return pool && pool->HAEnabled();
}

QString DestroyBondCommand::getBondName(const QSharedPointer<Network>& network) const
{
    if (!network)
        return "Bond";

    // Try to get the network name first
    QString networkName = network->GetName();
    if (!networkName.isEmpty())
        return networkName;

    // Otherwise try to get the PIF device name
    QList<QSharedPointer<PIF>> pifs = network->GetPIFs();
    if (!pifs.isEmpty())
    {
        QSharedPointer<PIF> pif = pifs.first();
        QString device = pif ? pif->GetDevice() : QString();
        if (!device.isEmpty())
            return device;
    }

    return "Bond";
}
