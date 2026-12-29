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

#include "gputabpage.h"
#include "ui_gputabpage.h"

#include "../controls/gpuplacementpolicypanel.h"
#include "../controls/gpurow.h"
#include "xenlib/xencache.h"
#include "xenlib/xen/actions/gpu/gpuhelpers.h"
#include "xenlib/xen/gpugroup.h"
#include "xenlib/xen/host.h"
#include "xenlib/xen/pgpu.h"
#include "xenlib/xen/pool.h"
#include "xenlib/xen/vgputype.h"

#include <QFrame>
#include <QLabel>
#include <QVBoxLayout>
#include <algorithm>

namespace
{
    // GPUs with the same settings share a row (C# GpuSettings)
    QString settingsOf(const QSharedPointer<PGPU>& pgpu)
    {
        QStringList enabled = pgpu->EnabledVGPUTypeRefs();
        QStringList supported = pgpu->SupportedVGPUTypeRefs();
        enabled.sort();
        supported.sort();
        return pgpu->GetName() + QLatin1Char('|') + enabled.join(QLatin1Char(',')) + QLatin1Char('|') + supported.join(QLatin1Char(','));
    }
}

GpuTabPage::GpuTabPage(QWidget* parent) : BaseTabPage(parent), ui(new Ui::GpuTabPage)
{
    this->ui->setupUi(this);
    this->ui->pageLayout->addStretch();
}

GpuTabPage::~GpuTabPage()
{
    this->removeObject();
    delete this->ui;
}

bool GpuTabPage::IsApplicableForObjectType(XenObjectType objectType) const
{
    return objectType == XenObjectType::Host || objectType == XenObjectType::Pool;
}

void GpuTabPage::OnPageShown()
{
    BaseTabPage::OnPageShown();
    this->refreshContent();
}

void GpuTabPage::OnPageHidden()
{
    BaseTabPage::OnPageHidden();
}

void GpuTabPage::removeObject()
{
    if (this->m_connection && this->m_connection->GetCache())
    {
        XenCache* cache = this->m_connection->GetCache();
        disconnect(cache, &XenCache::objectChanged, this, &GpuTabPage::onCacheObjectChanged);
        disconnect(cache, &XenCache::objectRemoved, this, &GpuTabPage::onCacheObjectRemoved);
        disconnect(cache, &XenCache::bulkUpdateComplete, this, &GpuTabPage::onCacheBulkUpdateComplete);
        disconnect(cache, &XenCache::cacheCleared, this, &GpuTabPage::onCacheCleared);
    }
}

void GpuTabPage::updateObject()
{
    if (!this->m_connection || !this->m_connection->GetCache())
        return;

    XenCache* cache = this->m_connection->GetCache();
    connect(cache, &XenCache::objectChanged, this, &GpuTabPage::onCacheObjectChanged, Qt::UniqueConnection);
    connect(cache, &XenCache::objectRemoved, this, &GpuTabPage::onCacheObjectRemoved, Qt::UniqueConnection);
    connect(cache, &XenCache::bulkUpdateComplete, this, &GpuTabPage::onCacheBulkUpdateComplete, Qt::UniqueConnection);
    connect(cache, &XenCache::cacheCleared, this, &GpuTabPage::onCacheCleared, Qt::UniqueConnection);
}

void GpuTabPage::refreshContent()
{
    this->rebuild();
}

bool GpuTabPage::shouldShowPlacementPolicyPanel() const
{
    if (!this->m_object || !this->m_object->GetConnection())
        return false;

    // C# GpuPage shows placement policy panel whenever connection has vGPU capability,
    // for both pool and host scopes.
    return GpuHelpers::VGpuCapability(this->m_object->GetConnection());
}

bool GpuTabPage::isShownHere(const QSharedPointer<PGPU>& pgpu) const
{
    if (!this->m_object || !pgpu || !pgpu->IsValid() || pgpu->SupportedVGPUTypeRefs().isEmpty())
        return false;

    return this->m_object->GetObjectType() == XenObjectType::Pool || pgpu->GetHostRef() == this->m_object->OpaqueRef();
}

void GpuTabPage::rebuild()
{
    while (QLayoutItem* item = this->ui->pageLayout->takeAt(0))
    {
        if (QWidget* w = item->widget())
            w->deleteLater();
        delete item;
    }
    this->m_policyPanel = nullptr;
    this->m_noGpuLabelContainer = nullptr;
    this->m_rowsByPgpuRef.clear();
    this->m_settingsByPgpuRef.clear();

    if (!this->m_object)
    {
        this->ui->pageLayout->addStretch();
        return;
    }

    XenCache* cache = this->m_object->GetCache();
    QList<QSharedPointer<PGPU>> pGpus = cache->GetAll<PGPU>(XenObjectType::PGPU);
    const bool isPool = this->m_object->GetObjectType() == XenObjectType::Pool;

    pGpus.erase(std::remove_if(pGpus.begin(), pGpus.end(),
                               [this](const QSharedPointer<PGPU>& pgpu) { return !this->isShownHere(pgpu); }),
                pGpus.end());

    std::sort(pGpus.begin(), pGpus.end(), [&](const QSharedPointer<PGPU>& a, const QSharedPointer<PGPU>& b) {
        const QSharedPointer<Host> ah = a ? a->GetHost() : QSharedPointer<Host>();
        const QSharedPointer<Host> bh = b ? b->GetHost() : QSharedPointer<Host>();
        const QString ahn = ah ? ah->GetName() : QString();
        const QString bhn = bh ? bh->GetName() : QString();
        if (ahn != bhn)
            return QString::compare(ahn, bhn, Qt::CaseInsensitive) < 0;
        const QString an = a ? a->GetName() : QString();
        const QString bn = b ? b->GetName() : QString();
        return QString::compare(an, bn, Qt::CaseInsensitive) < 0;
    });

    if (this->shouldShowPlacementPolicyPanel())
    {
        this->m_policyPanel = new GpuPlacementPolicyPanel(this->ui->pageContainer);
        this->m_policyPanel->SetXenObject(this->m_object);
        this->ui->pageLayout->addWidget(this->m_policyPanel);
    }

    QStringList keyOrder;
    QHash<QString, QList<QSharedPointer<PGPU>>> grouped;
    for (const QSharedPointer<PGPU>& pgpu : std::as_const(pGpus))
    {
        const QString key = settingsOf(pgpu);
        if (!grouped.contains(key))
            keyOrder.append(key);
        grouped[key].append(pgpu);
    }

    for (const QString& key : std::as_const(keyOrder))
    {
        const QList<QSharedPointer<PGPU>> rowGpus = grouped.value(key);
        GpuRow* row = new GpuRow(this->m_object, rowGpus, this->ui->pageContainer);
        this->ui->pageLayout->addWidget(row);
        for (const QSharedPointer<PGPU>& pgpu : rowGpus)
        {
            this->m_rowsByPgpuRef.insert(pgpu->OpaqueRef(), row);
            this->m_settingsByPgpuRef.insert(pgpu->OpaqueRef(), key);
        }
    }

    if (keyOrder.isEmpty())
    {
        this->m_noGpuLabelContainer = new QWidget(this->ui->pageContainer);
        QVBoxLayout* noLayout = new QVBoxLayout(this->m_noGpuLabelContainer);
        noLayout->setContentsMargins(8, 8, 8, 8);
        QFrame* frame = new QFrame(this->m_noGpuLabelContainer);
        frame->setFrameShape(QFrame::StyledPanel);
        QVBoxLayout* frameLayout = new QVBoxLayout(frame);
        QLabel* label = new QLabel(isPool ? tr("No GPUs were detected in this pool.") : tr("No GPUs were detected on this host."), frame);
        label->setWordWrap(true);
        frameLayout->addWidget(label);
        noLayout->addWidget(frame);
        this->ui->pageLayout->addWidget(this->m_noGpuLabelContainer);
    }

    this->ui->pageLayout->addStretch();
}

void GpuTabPage::onCacheObjectChanged(QSharedPointer<XenObject> object)
{
    if (!object || !this->isVisible() || object->GetConnection() != this->m_connection)
        return;

    // A rebuild checks all GPUs again, so only do it when the rows are not right anymore
    // (C# pgpu_PropertyChanged)
    switch (object->GetObjectType())
    {
        case XenObjectType::PGPU:
        {
            const QSharedPointer<PGPU> pgpu = qSharedPointerDynamicCast<PGPU>(object);
            GpuRow* row = this->m_rowsByPgpuRef.value(object->OpaqueRef(), nullptr);
            const bool shown = this->isShownHere(pgpu);
            if (shown != (row != nullptr) || (shown && settingsOf(pgpu) != this->m_settingsByPgpuRef.value(pgpu->OpaqueRef())))
                this->rebuild();
            else if (row)
                row->RefreshGpu(pgpu);
            break;
        }

        case XenObjectType::VGPU:
            for (auto it = this->m_rowsByPgpuRef.constBegin(); it != this->m_rowsByPgpuRef.constEnd(); ++it)
                it.value()->RefreshGpu(this->m_connection->GetCache()->ResolveObject<PGPU>(it.key()));
            break;

        case XenObjectType::VGPUType:
            this->rebuild();
            break;

        case XenObjectType::Host:
        case XenObjectType::Pool:
            // The licence decides whether vGPUs can be used; the panel follows its other changes itself
            if (this->shouldShowPlacementPolicyPanel() != (this->m_policyPanel != nullptr))
                this->rebuild();
            break;

        default:
            break;
    }
}

void GpuTabPage::onCacheObjectRemoved(QSharedPointer<XenObject> object)
{
    this->onCacheObjectChanged(object);
}

void GpuTabPage::onCacheBulkUpdateComplete(XenObjectType type, int count)
{
    Q_UNUSED(count);
    if (!this->isVisible())
        return;
    if (type == XenObjectType::PGPU
        || type == XenObjectType::GPUGroup
        || type == XenObjectType::VGPU
        || type == XenObjectType::VGPUType
        || type == XenObjectType::Host
        || type == XenObjectType::Pool)
    {
        this->rebuild();
    }
}

void GpuTabPage::onCacheCleared()
{
    if (this->isVisible())
        this->rebuild();
}
