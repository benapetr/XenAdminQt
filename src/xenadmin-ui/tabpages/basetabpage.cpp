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

#include "basetabpage.h"
#include "xenlib/xen/vm.h"
#include "xenlib/xen/xenobject.h"
#include "xenlib/xencache.h"


BaseTabPage::BaseTabPage(QWidget* parent) : QWidget(parent)
{
    // One change on the server arrives as several objects
    this->m_relatedTimer.setSingleShot(true);
    this->m_relatedTimer.setInterval(100);
    this->m_toolsTimer.setSingleShot(true);
    const auto refresh = [this]()
    {
        if (!this->m_object)
            return;
        if (this->isVisible())
            this->refreshContent();
        else
            this->MarkDirty();
    };
    connect(&this->m_relatedTimer, &QTimer::timeout, this, refresh);
    connect(&this->m_toolsTimer, &QTimer::timeout, this, refresh);
}

BaseTabPage::~BaseTabPage()
{
}

void BaseTabPage::SetObject(QSharedPointer<XenObject> object)
{
    const bool hadObject = !this->m_object.isNull();
    const bool hasNewObject = !object.isNull();
    const bool sameObject = hadObject
                            && hasNewObject
                            && this->m_connection == object->GetConnection()
                            && this->m_object->GetObjectType() == object->GetObjectType()
                            && this->m_object->OpaqueRef() == object->OpaqueRef();

    if (!sameObject)
    {
        disconnect(this->m_itemChangedConnection);
        disconnect(this->m_itemRemovedConnection);
        this->m_relatedTimer.stop();
        this->m_toolsTimer.stop();
    }

    if (!hasNewObject)
    {
        if (hadObject)
            this->removeObject();

        this->m_object.clear();
        this->m_objectData.clear();
        this->m_connection = nullptr;
        this->m_isDirty = false;
        return;
    }

    if (sameObject)
    {
        this->m_object = object;
        this->m_objectData = object->GetData();
        this->updateObject();

        if (this->m_isDirty)
            this->refreshContent();

        this->m_isDirty = false;
        return;
    }

    if (hadObject)
        this->removeObject();

    this->m_object = object;
    this->m_objectData = object->GetData();
    this->m_connection = object->GetConnection();
    XenCache* cache = this->m_connection ? this->m_connection->GetCache() : nullptr;
    if (cache && !this->m_relatedTypes.isEmpty())
    {
        this->m_itemChangedConnection = connect(cache, &XenCache::itemChanged, this,
            [this](XenConnection*, XenObjectType type, const QString& ref) { this->onItemChanged(type, ref, false); });
        this->m_itemRemovedConnection = connect(cache, &XenCache::itemRemoved, this,
            [this](XenConnection*, XenObjectType type, const QString& ref) { this->onItemChanged(type, ref, true); });
    }
    this->updateObject();
    this->refreshContent();
    this->m_isDirty = false;
}

void BaseTabPage::MarkDirty()
{
    this->m_isDirty = true;
}

bool BaseTabPage::IsDirty() const
{
    return this->m_isDirty;
}

bool BaseTabPage::HasObjectFromConnection(XenConnection* connection) const
{
    return connection && !this->m_object.isNull() && this->m_object->GetConnection() == connection;
}

void BaseTabPage::ClearObjectIfFromConnection(XenConnection* connection)
{
    if (this->HasObjectFromConnection(connection))
        this->SetObject(QSharedPointer<XenObject>());
}

void BaseTabPage::OnPageShown()
{
    // Default implementation does nothing
    // Subclasses can override to start timers, etc.
}

void BaseTabPage::OnPageHidden()
{
    // Default implementation does nothing
    // Subclasses can override to stop timers, etc.
}

void BaseTabPage::refreshContent()
{
    // Default implementation does nothing
    // Subclasses must override to display content
}

void BaseTabPage::removeObject()
{

}

void BaseTabPage::updateObject()
{

}

void BaseTabPage::refreshOnChangesOf(const QList<XenObjectType>& types)
{
    this->m_relatedTypes = types;
}

void BaseTabPage::refreshWhenToolsAreKnown(const VM& vm)
{
    const int seconds = vm.GetToolsGracePeriod();
    if (seconds > 0 && vm.IsRunning() && (vm.GetVirtualizationStatus() & 1)) // 1 = Unknown
        this->m_toolsTimer.start((seconds + 1) * 1000);
}

bool BaseTabPage::isRelated(XenObjectType type, const QString& ref) const
{
    Q_UNUSED(type);
    Q_UNUSED(ref);
    return true;
}

void BaseTabPage::onItemChanged(XenObjectType type, const QString& ref, bool removed)
{
    // What a removed object belonged to can't be told any more
    if (this->m_relatedTypes.contains(type) && (removed || this->isRelated(type, ref)) && !this->m_relatedTimer.isActive())
        this->m_relatedTimer.start();
}

void BaseTabPage::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);

    // Not every way to show the page again goes through SetObject()
    if (this->m_isDirty && this->m_object && !this->m_relatedTypes.isEmpty())
        this->SetObject(this->m_object);
}
