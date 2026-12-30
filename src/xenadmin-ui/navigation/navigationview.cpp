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

#include "xenlib/xensearch/searchmanager.h"
#include "navigationview.h"
#include "globals.h"
#include "ui_navigationview.h"
#include "../iconmanager.h"
#include "../settingsmanager.h"
#include "../connectionprofile.h"
#include "xenadmin-ui/xensearch/treesearch.h"
#include "xenlib/xen/network/connectionsmanager.h"
#include "xenlib/xen/network/connection.h"
#include "xenlib/xencache.h"
#include "xenlib/vmhelpers.h"
#include "xenlib/xensearch/grouping.h"
#include "xenlib/xensearch/groupingtag.h"
#include "xenlib/xensearch/queryscope.h"
#include "xenlib/xensearch/search.h"
#include "xenlib/xensearch/query.h"
#include "xenlib/xensearch/queries.h"
#include "xenlib/xen/vm.h"
#include "xenlib/xen/host.h"
#include "xenlib/xen/pool.h"
#include "xenlib/xen/sr.h"
#include "xenlib/xensearch/groupingtag.h"
#include "xenlib/xen/folder.h"
#include "xenlib/folders/foldersmanager.h"
#include <QDebug>
#include <QApplication>
#include <QDropEvent>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QMimeData>
#include <QScrollBar>

using namespace XenSearch;

static bool isTypeRelevantForTree(XenObjectType type)
{
    return type == XenObjectType::Pool ||
           type == XenObjectType::Host ||
           type == XenObjectType::VM ||
           type == XenObjectType::SR ||
           type == XenObjectType::VDI ||
           type == XenObjectType::Network ||
           type == XenObjectType::Folder ||
           type == XenObjectType::VMAppliance;
}

NavigationView::NavigationView(QWidget* parent)  : QWidget(parent), ui(new Ui::NavigationView), m_refreshTimer(new QTimer(this)), m_typeGrouping(new TypeGrouping()) // Create TypeGrouping for Objects view
{
    this->ui->setupUi(this);
    this->ui->treeWidget->header()->setStretchLastSection(false);
    this->ui->treeWidget->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    this->ui->treeWidget->header()->setResizeContentsPrecision(-1);
    this->m_treeBuilder = new MainWindowTreeBuilder(this->ui->treeWidget, this);

    SettingsManager& settings = SettingsManager::instance();
    this->m_viewFilters.showDefaultTemplates = settings.GetDefaultTemplatesVisible();
    this->m_viewFilters.showUserTemplates = settings.GetUserTemplatesVisible();
    this->m_viewFilters.showLocalStorage = settings.GetLocalSRsVisible();
    this->m_viewFilters.showHiddenObjects = settings.GetShowHiddenObjects();

    // Setup debounce timer for cache updates (200ms delay)
    this->m_refreshTimer->setSingleShot(true);
    this->m_refreshTimer->setInterval(200);
    connect(this->m_refreshTimer, &QTimer::timeout, this, &NavigationView::onRefreshTimerTimeout);

    // Connect tree widget signals to our signals
    // Emit before-selected signal before selection changes (C# TreeView.BeforeSelect)
    connect(this->ui->treeWidget, &QTreeWidget::currentItemChanged,
            this, [this](QTreeWidgetItem* current, QTreeWidgetItem* previous) {
                Q_UNUSED(current);
                Q_UNUSED(previous);
                // Not while the tree is rebuilt and the selection restored
                if (!this->m_suppressSelectionSignals)
                    emit this->treeNodeBeforeSelected();
            });

    // Connect selection changed signal with suppression check
    connect(this->ui->treeWidget, &QTreeWidget::itemSelectionChanged,
            this, [this]() {
                // Don't emit signal during tree rebuild (matches C# ignoring selection changes during BeginUpdate)
                if (!this->m_suppressSelectionSignals)
                {
                    emit this->treeViewSelectionChanged();
                }
            });

    connect(this->ui->treeWidget, &QTreeWidget::itemClicked, this, &NavigationView::treeNodeClicked);
    connect(this->ui->treeWidget, &QTreeWidget::itemDoubleClicked, this, &NavigationView::onTreeItemDoubleClicked);
    connect(this->ui->treeWidget, &QTreeWidget::customContextMenuRequested, this, &NavigationView::treeNodeRightClicked);

    this->updateDragDropAvailability();
    this->ui->treeWidget->viewport()->installEventFilter(this);

    // Connect search box (matches C# searchTextBox_TextChanged line 215)
    connect(this->ui->searchLineEdit, &QLineEdit::textChanged, this, &NavigationView::onSearchTextChanged);

    Xen::ConnectionsManager *connection_manager = Xen::ConnectionsManager::instance();
    connect(connection_manager, &Xen::ConnectionsManager::connectionAdded, this, &NavigationView::onConnectionAdded);
    connect(connection_manager, &Xen::ConnectionsManager::connectionRemoved, this, &NavigationView::onConnectionRemoved);

    const QList<XenConnection*> connections = connection_manager->GetAllConnections();
    for (XenConnection* connection : connections)
        this->connectCacheSignals(connection);
}

NavigationView::~NavigationView()
{
    delete this->m_typeGrouping;
    delete this->m_objectsSearch;
    qDeleteAll(this->m_organizationSearches);
    qDeleteAll(this->m_savedSearches);
    delete this->ui;
}

QTreeWidget* NavigationView::TreeWidget() const
{
    return this->ui->treeWidget;
}

void NavigationView::FocusTreeView()
{
    this->ui->treeWidget->setFocus();
}

void NavigationView::FocusSearchBox()
{
    this->ui->searchLineEdit->setFocus(Qt::ShortcutFocusReason);
    this->ui->searchLineEdit->selectAll();
}

void NavigationView::RequestRefreshTreeView()
{
    // Matches C# TreeView BeginUpdate/EndUpdate pattern with PersistExpandedNodes/RestoreExpandedNodes
    // Suppress selection signals while rebuilding to avoid clearing selection in MainWindow
    this->m_suppressSelectionSignals = true;

    this->ui->treeWidget->setUpdatesEnabled(false); // Suspend painting
    QScrollBar* verticalBar = this->ui->treeWidget->verticalScrollBar();
    QScrollBar* horizontalBar = this->ui->treeWidget->horizontalScrollBar();
    const int savedVertical = verticalBar ? verticalBar->value() : 0;
    const int savedHorizontal = horizontalBar ? horizontalBar->value() : 0;

    // Persist current selection before rebuild. Expansion state is handled by MainWindowTreeBuilder.
    this->persistSelection();

    // Rebuild tree based on navigation mode
    switch (this->m_navigationMode)
    {
        case NavigationPane::Infrastructure:
            this->buildInfrastructureTree();
            break;
        case NavigationPane::Objects:
            this->buildObjectsTree();
            break;
        case NavigationPane::Tags:
        case NavigationPane::Folders:
        case NavigationPane::CustomFields:
        case NavigationPane::vApps:
            this->buildOrganizationTree();
            break;
        case NavigationPane::SavedSearch:
            this->buildSavedSearchTree();
            break;
        default:
            this->buildInfrastructureTree();
            break;
    }

    // Restore selection after rebuild. Expansion state is handled by MainWindowTreeBuilder.
    const bool selectionRestored = !this->m_savedSelectionKeys.isEmpty()
        || (!this->m_savedSelectionType.isEmpty() && !this->m_savedSelectionRef.isEmpty());
    this->restoreSelection();

    this->ui->treeWidget->resizeColumnToContents(0);
    this->ui->treeWidget->setUpdatesEnabled(true); // Resume painting
    if (verticalBar)
        verticalBar->setValue(savedVertical);
    if (horizontalBar)
        horizontalBar->setValue(savedHorizontal);

    // Re-enable selection signals and emit a single change notification if we restored selection
    this->m_suppressSelectionSignals = false;
    if (selectionRestored && (this->ui->treeWidget->currentItem() || this->m_disconnectedEntryReplaced))
    {
        emit this->treeViewSelectionChanged();
    }

    emit this->treeViewRefreshed();
}

void NavigationView::SetViewFilters(const ViewFilters& filters)
{
    this->m_viewFilters = filters;
    TreeSearch::ResetDefaultTreeSearch();
    this->RequestRefreshTreeView();
}

void NavigationView::ResetSearchBox()
{
    this->ui->searchLineEdit->clear();
}

void NavigationView::SetInSearchMode(bool enabled)
{
    // Matches C# NavigationView.InSearchMode property (line 120): only used by
    // SaveAndRestoreTreeViewFocus, there is nothing to show for it
    this->m_inSearchMode = enabled;
}

void NavigationView::SaveAndRestoreTreeViewFocus(const std::function<void()>& f)
{
    const bool treeViewHasFocus = this->ui->treeWidget->hasFocus();

    f();

    if (!this->m_inSearchMode && treeViewHasFocus)
        this->FocusTreeView();
}

void NavigationView::SetNavigationMode(NavigationPane::NavigationMode mode)
{
    // Matches C# NavigationView.NavigationMode property (line 114)
    if (this->m_navigationMode != mode)
    {
        this->m_navigationMode = mode;
        this->m_otherView = true;
        this->updateDragDropAvailability();
    }
}

void NavigationView::SetSavedSearch(const QString& uuid)
{
    if (this->m_savedSearchUuid != uuid)
        this->m_otherView = true;
    this->m_savedSearchUuid = uuid;
}

// C# NavigationView with CurrentSearch set to a saved search: its results, grouped as it says
void NavigationView::buildSavedSearchTree()
{
    // Reuse the Search built from this XML before: the tree from the last refresh still points
    // at its grouping. An edited search gets a new one.
    QString xml;
    for (const SearchManager::Entry& entry : SearchManager::instance()->GetSearches())
    {
        if (entry.uuid == this->m_savedSearchUuid)
        {
            xml = entry.xml;
            break;
        }
    }

    Search* baseSearch = xml.isEmpty() ? nullptr : this->m_savedSearches.value(xml);
    if (!baseSearch && !xml.isEmpty())
    {
        baseSearch = SearchManager::instance()->CreateSearch(this->m_savedSearchUuid);
        if (baseSearch)
            this->m_savedSearches.insert(xml, baseSearch);
    }

    if (!baseSearch)
    {
        // The search is gone (deleted, or its pool disconnected)
        this->buildInfrastructureTree();
        return;
    }

    Search* effectiveSearch = baseSearch->AddFullTextFilter(this->GetSearchText());
    XenConnection* connection = this->primaryConnection();
    if (Grouping* grouping = effectiveSearch->GetGrouping())
        grouping->SetConnection(connection);

    QTreeWidgetItem* root = this->m_treeBuilder->CreateNewRootNode(effectiveSearch, MainWindowTreeBuilder::NavigationMode::SavedSearch, connection);
    this->m_treeBuilder->RefreshTreeView(root, this->GetSearchText(), MainWindowTreeBuilder::NavigationMode::SavedSearch);

    // The filtered copy shares the base search's grouping and does not own it
    if (effectiveSearch != baseSearch)
        delete effectiveSearch;
}

void NavigationView::updateDragDropAvailability()
{
    // Drag/drop commands are meaningful only in organization views for tags/folders.
    const bool enabled = (this->m_navigationMode == NavigationPane::Tags ||
                          this->m_navigationMode == NavigationPane::Folders);
    this->ui->treeWidget->setDragEnabled(enabled);
    this->ui->treeWidget->setAcceptDrops(enabled);
    this->ui->treeWidget->setDropIndicatorShown(enabled);
    this->ui->treeWidget->setDragDropMode(enabled
        ? QAbstractItemView::DragDrop
        : QAbstractItemView::NoDragDrop);
}

QString NavigationView::GetSearchText() const
{
    return this->ui->searchLineEdit->text();
}

void NavigationView::SetSearchText(const QString& text)
{
    this->ui->searchLineEdit->setText(text);
}

void NavigationView::onCacheObjectChanged(XenConnection* connection, XenObjectType type, const QString& ref)
{
    if (isTypeRelevantForTree(type))
    {
        this->scheduleRefresh();
    } else if (type == XenObjectType::HostMetrics && connection)
    {
        // They change all the time, but only this makes a difference
        const bool live = connection->GetCache()->ResolveObjectData(type, ref).value("live").toBool();
        if (!this->m_liveHosts.contains(ref) || this->m_liveHosts.value(ref) != live)
            this->scheduleRefresh();
        this->m_liveHosts.insert(ref, live);
    }
}

void NavigationView::scheduleRefresh()
{
    // Debounce: restart timer on each call
    // This coalesces multiple rapid cache updates into a single tree refresh
    this->m_refreshTimer->start();
}

void NavigationView::onRefreshTimerTimeout()
{
    // Timer fired - perform actual refresh
    this->RequestRefreshTreeView();
}

void NavigationView::onConnectionAdded(XenConnection* connection)
{
    this->connectCacheSignals(connection);
    this->scheduleRefresh();
}

void NavigationView::onConnectionRemoved(XenConnection* connection)
{
    this->disconnectCacheSignals(connection);
    this->scheduleRefresh();
}

void NavigationView::connectCacheSignals(XenConnection* connection)
{
    if (!connection)
        return;

    XenCache* cache = connection->GetCache();
    if (!cache)
        return;

    if (!this->m_cacheChangedHandlers.contains(connection))
    {
        this->m_cacheChangedHandlers.insert(connection, connect(cache, &XenCache::itemChanged, this, &NavigationView::onCacheObjectChanged));
    }

    if (!this->m_cacheRemovedHandlers.contains(connection))
    {
        this->m_cacheRemovedHandlers.insert(connection, connect(cache, &XenCache::itemRemoved, this, &NavigationView::onCacheObjectChanged));
    }
}

void NavigationView::disconnectCacheSignals(XenConnection* connection)
{
    if (!connection)
        return;

    if (this->m_cacheChangedHandlers.contains(connection))
        disconnect(this->m_cacheChangedHandlers.take(connection));
    if (this->m_cacheRemovedHandlers.contains(connection))
        disconnect(this->m_cacheRemovedHandlers.take(connection));
}

XenConnection* NavigationView::primaryConnection() const
{
    const QList<XenConnection*> connections = Xen::ConnectionsManager::instance()->GetAllConnections();
    for (XenConnection* connection : connections)
    {
        if (connection->IsConnected() && connection->GetCache())
            return connection;
    }

    for (XenConnection* connection : connections)
    {
        if (connection->GetCache())
            return connection;
    }

    return connections.isEmpty() ? nullptr : connections.first();
}

QueryScope* NavigationView::buildTreeSearchScope() const
{
    ObjectTypes types = Search::DefaultObjectTypes();
    types |= ObjectTypes::Pool;

    SettingsManager& settings = SettingsManager::instance();

    if (settings.GetDefaultTemplatesVisible())
        types |= ObjectTypes::DefaultTemplate;

    if (settings.GetUserTemplatesVisible())
        types |= ObjectTypes::UserTemplate;

    if (settings.GetLocalSRsVisible())
        types |= ObjectTypes::LocalSR;

    return new QueryScope(types);
}

void NavigationView::onSearchTextChanged(const QString& text)
{
    // Matches C# NavigationView.searchTextBox_TextChanged (line 215)
    // The tree builds apply the full-text filter from the search box
    Q_UNUSED(text);
    this->RequestRefreshTreeView();
}

void NavigationView::showEmptyTreePlaceholder(const QString& rootText)
{
    this->ui->treeWidget->clear();

    QTreeWidgetItem* root = new QTreeWidgetItem(this->ui->treeWidget);
    root->setText(0, rootText);
    root->setExpanded(true);

    QTreeWidgetItem* placeholder = new QTreeWidgetItem(root);
    placeholder->setText(0, QStringLiteral("Connect to a XenServer"));
    placeholder->setData(0, Qt::UserRole + 4, QStringLiteral("connect"));
}

void NavigationView::buildInfrastructureTree()
{
    QList<XenConnection*> connections = Xen::ConnectionsManager::instance()->GetAllConnections();

    if (connections.isEmpty())
    {
        this->showEmptyTreePlaceholder(XENADMIN_BRANDING_NAME);
        return;
    }

    Search* baseSearch = TreeSearch::DefaultTreeSearch();
    Search* effectiveSearch = baseSearch->AddFullTextFilter(this->GetSearchText());

    QTreeWidgetItem* root = this->m_treeBuilder->CreateNewRootNode(
        effectiveSearch,
        MainWindowTreeBuilder::NavigationMode::Infrastructure,
        nullptr);

    this->m_treeBuilder->RefreshTreeView(
        root,
        this->GetSearchText(),
        MainWindowTreeBuilder::NavigationMode::Infrastructure);

    if (effectiveSearch != baseSearch)
        delete effectiveSearch;

}

void NavigationView::buildObjectsTree()
{
    const QList<XenConnection*> connections = Xen::ConnectionsManager::instance()->GetAllConnections();
    if (connections.isEmpty())
    {
        this->showEmptyTreePlaceholder(QStringLiteral("Objects"));
        return;
    }

    if (!this->m_objectsSearch)
    {
        // Match C# OrganizationViewObjects scope: all searchable objects except folders.
        ObjectTypes types = ObjectTypes::AllExcFolders;
        QueryScope* scope = new QueryScope(types);
        Query* query = new Query(scope, nullptr);
        this->m_objectsSearch = new Search(query, new TypeGrouping(nullptr), "Objects", QString(), false);
    }

    Search* baseSearch = this->m_objectsSearch;
    Search* effectiveSearch = baseSearch->AddFullTextFilter(this->GetSearchText());

    QTreeWidgetItem* root = this->m_treeBuilder->CreateNewRootNode(
        effectiveSearch,
        MainWindowTreeBuilder::NavigationMode::Objects,
        nullptr);

    this->m_treeBuilder->RefreshTreeView(
        root,
        this->GetSearchText(),
        MainWindowTreeBuilder::NavigationMode::Objects);

    if (effectiveSearch != baseSearch)
        delete effectiveSearch;
}

void NavigationView::onTreeItemDoubleClicked(QTreeWidgetItem* item, int column)
{
    Q_UNUSED(column);
    if (!item || !(QApplication::mouseButtons() & Qt::LeftButton))
        return;

    const QVariant action = item->data(0, Qt::UserRole + 4);
    if (action.toString() == QLatin1String("connect"))
    {
        emit this->connectToServerRequested();
        return;
    }

    const auto object = item->data(0, Qt::UserRole).value<QSharedPointer<XenObject>>();
    if (!object)
        return;

    // A double-click applies to the clicked node, not other selected VMs.
    this->ui->treeWidget->setCurrentItem(item, 0, QItemSelectionModel::ClearAndSelect);
    emit this->treeNodeActivated(object);
}

bool NavigationView::eventFilter(QObject* watched, QEvent* event)
{
    if (this->ui->treeWidget->dragDropMode() == QAbstractItemView::NoDragDrop)
        return QWidget::eventFilter(watched, event);

    if (watched == this->ui->treeWidget->viewport() && event->type() == QEvent::Drop)
    {
        this->handleTreeDropEvent(static_cast<QDropEvent*>(event));
        return true;
    }

    return QWidget::eventFilter(watched, event);
}

void NavigationView::handleTreeDropEvent(QDropEvent* dropEvent)
{
    if (!dropEvent)
        return;

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    QTreeWidgetItem* targetItem = this->ui->treeWidget->itemAt(dropEvent->position().toPoint());
#else
    QTreeWidgetItem* targetItem = this->ui->treeWidget->itemAt(dropEvent->pos());
#endif
    if (!targetItem)
    {
        dropEvent->ignore();
        return;
    }

    const QString commandKey = this->buildDragDropCommandKey(targetItem);
    if (commandKey.isEmpty())
    {
        dropEvent->ignore();
        return;
    }

    emit this->dragDropCommandActivated(commandKey);
    dropEvent->acceptProposedAction();
}

QString NavigationView::buildDragDropCommandKey(QTreeWidgetItem* targetItem) const
{
    if (!targetItem)
        return QString();

    QVariant objVar = targetItem->data(0, Qt::UserRole);
    if (objVar.canConvert<QSharedPointer<XenObject>>())
    {
        QSharedPointer<XenObject> obj = objVar.value<QSharedPointer<XenObject>>();
        if (obj && obj->GetObjectType() == XenObjectType::Folder)
            return QStringLiteral("folder:%1").arg(obj->OpaqueRef());
    }

    QVariant groupTagVar = targetItem->data(0, Qt::UserRole + 3);
    if (!GroupingTag::FromVariant(groupTagVar))
        return QString();

    GroupingTag* groupingTag = GroupingTag::FromVariant(groupTagVar);
    if (!groupingTag || !groupingTag->getGrouping())
        return QString();

    if (dynamic_cast<TagsGrouping*>(groupingTag->getGrouping()))
    {
        const QString tag = groupingTag->getGroup().toString().trimmed();
        if (!tag.isEmpty() && tag.compare(QStringLiteral("Tags"), Qt::CaseInsensitive) != 0)
            return QStringLiteral("tag:%1").arg(tag);
        return QString();
    }

    if (dynamic_cast<FolderGrouping*>(groupingTag->getGrouping()))
    {
        const QString path = groupingTag->getGroup().toString().trimmed();
        if (path.isEmpty())
            return QString();

        if (path.compare(QStringLiteral("Folders"), Qt::CaseInsensitive) == 0)
            return QStringLiteral("folder:%1").arg(FoldersManager::PATH_SEPARATOR);

        if (path.startsWith(FoldersManager::PATH_SEPARATOR))
            return QStringLiteral("folder:%1").arg(path);
    }

    return QString();
}

void NavigationView::buildOrganizationTree()
{
    MainWindowTreeBuilder::NavigationMode mode = MainWindowTreeBuilder::NavigationMode::Tags;
    Search* baseSearch = this->m_organizationSearches.value(this->m_navigationMode);
    Query* query = nullptr;
    Grouping* grouping = nullptr;

    switch (this->m_navigationMode)
    {
        case NavigationPane::Tags:
            mode = MainWindowTreeBuilder::NavigationMode::Tags;
            query = new Query(new QueryScope(ObjectTypes::AllIncFolders), new ListEmptyQuery(PropertyNames::tags, false));
            grouping = new TagsGrouping(nullptr);
            break;
        case NavigationPane::Folders:
            mode = MainWindowTreeBuilder::NavigationMode::Folders;
            query = new Query(new QueryScope(ObjectTypes::AllIncFolders), new NullPropertyQuery(PropertyNames::folder, false));
            grouping = new FolderGrouping(nullptr);
            break;
        case NavigationPane::CustomFields:
            mode = MainWindowTreeBuilder::NavigationMode::CustomFields;
            query = new Query(new QueryScope(ObjectTypes::AllIncFolders), new BoolQuery(PropertyNames::has_custom_fields, true));
            grouping = new AllCustomFieldsGrouping(nullptr);
            break;
        case NavigationPane::vApps:
            mode = MainWindowTreeBuilder::NavigationMode::vApps;
            query = new Query(new QueryScope(ObjectTypes::AllIncFolders | ObjectTypes::Appliance), new BoolQuery(PropertyNames::in_any_appliance, true));
            grouping = new VAppGrouping(nullptr);
            break;
        default:
            return;
    }

    // Built once per view: the tree's GroupingTags keep pointing at its grouping
    if (baseSearch)
    {
        delete query;
        delete grouping;
    } else
    {
        baseSearch = new Search(query, grouping, "", "", false);
        this->m_organizationSearches.insert(this->m_navigationMode, baseSearch);
    }

    Search* effectiveSearch = baseSearch->AddFullTextFilter(this->GetSearchText());
    XenConnection* connection = this->primaryConnection();
    if (Grouping* grouping = effectiveSearch->GetGrouping())
        grouping->SetConnection(connection);

    QTreeWidgetItem* root = this->m_treeBuilder->CreateNewRootNode(effectiveSearch, mode, connection);
    this->m_treeBuilder->RefreshTreeView(root, this->GetSearchText(), mode);

    if (effectiveSearch != baseSearch)
        delete effectiveSearch;
}

// ========== Tree State Preservation Methods ==========

QTreeWidgetItem* NavigationView::findItemByTypeAndRef(const QString& type, const QString& ref, QTreeWidgetItem* parent) const
{
    if (!parent)
        return nullptr;

    int count = parent->childCount();
    for (int i = 0; i < count; ++i)
    {
        QTreeWidgetItem* child = parent->child(i);
        
        // Extract XenObject from UserRole
        QVariant data = child->data(0, Qt::UserRole);
        
        // Check if it's a XenObject
        if (data.canConvert<QSharedPointer<XenObject>>())
        {
            QSharedPointer<XenObject> obj = data.value<QSharedPointer<XenObject>>();
            if (obj && obj->GetObjectTypeName() == type && obj->OpaqueRef() == ref)
            {
                return child;
            }
        }

        // Recurse for children
        QTreeWidgetItem* found = this->findItemByTypeAndRef(type, ref, child);
        if (found)
        {
            return found;
        }
    }

    return nullptr;
}

void NavigationView::persistSelection()
{
    // Save all selected XenObject items (multi-selection persistence).
    this->m_savedSelectionKeys.clear();
    const QList<QTreeWidgetItem*> selectedItems = this->ui->treeWidget->selectedItems();
    for (QTreeWidgetItem* item : selectedItems)
    {
        if (!item)
            continue;

        QVariant data = item->data(0, Qt::UserRole);
        if (data.canConvert<QSharedPointer<XenObject>>())
        {
            QSharedPointer<XenObject> obj = data.value<QSharedPointer<XenObject>>();
            if (obj)
            {
                const QString key = obj->GetObjectTypeName() + ":" + obj->OpaqueRef();
                if (!key.isEmpty() && !this->m_savedSelectionKeys.contains(key))
                    this->m_savedSelectionKeys.append(key);
            }
        }
    }

    // Save primary item (for current-item restoration).
    QTreeWidgetItem* currentItem = this->ui->treeWidget->currentItem();
    if (currentItem)
    {
        QVariant data = currentItem->data(0, Qt::UserRole);
        if (data.canConvert<QSharedPointer<XenObject>>())
        {
            QSharedPointer<XenObject> obj = data.value<QSharedPointer<XenObject>>();
            if (obj)
            {
                this->m_savedSelectionType = obj->GetObjectTypeName();
                this->m_savedSelectionRef = obj->OpaqueRef();
            } else
            {
                this->m_savedSelectionType.clear();
                this->m_savedSelectionRef.clear();
            }
        } else
        {
            this->m_savedSelectionType.clear();
            this->m_savedSelectionRef.clear();
        }
    } else
    {
        this->m_savedSelectionType.clear();
        this->m_savedSelectionRef.clear();
    }

    // Groups and the root have no object. Those of another view are not looked for.
    const bool isKept = currentItem && currentItem->isSelected() && !this->m_otherView;
    this->m_savedGroup = isKept ? currentItem->data(0, Qt::UserRole + 3) : QVariant();
    this->m_savedRoot = isKept && !currentItem->parent();
    const QSharedPointer<XenObject> object = isKept ? currentItem->data(0, Qt::UserRole).value<QSharedPointer<XenObject>>() : QSharedPointer<XenObject>();
    this->m_savedDisconnected = object && object->GetObjectType() == XenObjectType::Host && !object->OpaqueRef().startsWith("OpaqueRef:") ? object->GetConnection() : nullptr;
    this->m_otherView = false;
}

void NavigationView::restoreSelection()
{
    // Block selection signals during restore
    this->m_suppressSelectionSignals = true;

    // Restore full selection first.
    this->ui->treeWidget->clearSelection();
    QTreeWidgetItem* firstRestoredItem = nullptr;
    for (const QString& key : this->m_savedSelectionKeys)
    {
        const int colon = key.indexOf(':');
        if (colon <= 0 || colon >= key.length() - 1)
            continue;

        const QString type = key.left(colon);
        const QString ref = key.mid(colon + 1);
        QTreeWidgetItem* itemToSelect = nullptr;
        const int topCount = this->ui->treeWidget->topLevelItemCount();
        for (int i = 0; i < topCount; ++i)
        {
            QTreeWidgetItem* rootItem = this->ui->treeWidget->topLevelItem(i);
            itemToSelect = this->findItemByTypeAndRef(type, ref, rootItem);

            if (!itemToSelect)
            {
                // Check root item itself
                QVariant data = rootItem->data(0, Qt::UserRole);
                QString rootType;
                QString rootRef;
                QSharedPointer<XenObject> obj = data.value<QSharedPointer<XenObject>>();
                if (obj)
                {
                    rootType = obj->GetObjectTypeName();
                    rootRef = obj->OpaqueRef();
                }
                
                if (rootType == type && rootRef == ref)
                {
                    itemToSelect = rootItem;
                }
            }

            if (itemToSelect)
            {
                break;
            }
        }

        if (!itemToSelect)
            continue;

        itemToSelect->setSelected(true);
        if (!firstRestoredItem)
            firstRestoredItem = itemToSelect;
    }

    // Restore primary/current item.
    QTreeWidgetItem* primaryItem = nullptr;
    if (!this->m_savedSelectionType.isEmpty() && !this->m_savedSelectionRef.isEmpty())
    {
        const int topCount = this->ui->treeWidget->topLevelItemCount();
        for (int i = 0; i < topCount; ++i)
        {
            QTreeWidgetItem* rootItem = this->ui->treeWidget->topLevelItem(i);
            primaryItem = this->findItemByTypeAndRef(this->m_savedSelectionType, this->m_savedSelectionRef, rootItem);
            if (!primaryItem)
            {
                QVariant data = rootItem->data(0, Qt::UserRole);
                QSharedPointer<XenObject> obj = data.value<QSharedPointer<XenObject>>();
                if (obj && obj->GetObjectTypeName() == this->m_savedSelectionType && obj->OpaqueRef() == this->m_savedSelectionRef)
                    primaryItem = rootItem;
            }

            if (primaryItem)
                break;
        }
    }

    // The entry of a disconnected server is replaced by its pool or server once it is connected
    XenCache* cache = !primaryItem && !firstRestoredItem && this->m_savedDisconnected && this->m_savedDisconnected->IsConnected()
        ? this->m_savedDisconnected->GetCache() : nullptr;
    const QSharedPointer<Pool> poolOfOne = cache ? cache->GetPoolOfOne() : QSharedPointer<Pool>();
    this->m_disconnectedEntryReplaced = !poolOfOne.isNull();
    if (poolOfOne)
    {
        QSharedPointer<XenObject> top = cache->GetPool();
        if (!top)
            top = poolOfOne->GetMasterHost();
        for (QTreeWidgetItemIterator it(this->ui->treeWidget); top && *it && !primaryItem; ++it)
        {
            const QSharedPointer<XenObject> object = (*it)->data(0, Qt::UserRole).value<QSharedPointer<XenObject>>();
            if (object && object->GetConnection() == top->GetConnection() && object->GetObjectType() == top->GetObjectType() && object->OpaqueRef() == top->OpaqueRef())
                primaryItem = *it;
        }
        if (primaryItem)
            primaryItem->setSelected(true);
    } else if (!primaryItem && !firstRestoredItem)
    {
        if (const GroupingTag* group = GroupingTag::FromVariant(this->m_savedGroup))
        {
            for (QTreeWidgetItemIterator it(this->ui->treeWidget); *it && !primaryItem; ++it)
            {
                const GroupingTag* tag = GroupingTag::FromVariant((*it)->data(0, Qt::UserRole + 3));
                if (tag && *tag == *group)
                    primaryItem = *it;
            }
        } else if (this->m_savedRoot)
        {
            primaryItem = this->ui->treeWidget->topLevelItem(0);
        }
        if (primaryItem)
            primaryItem->setSelected(true);
    }

    if (primaryItem)
        this->ui->treeWidget->setCurrentItem(primaryItem, 0, QItemSelectionModel::NoUpdate);
    else if (firstRestoredItem)
        this->ui->treeWidget->setCurrentItem(firstRestoredItem, 0, QItemSelectionModel::NoUpdate);

    // Re-enable selection signals
    this->m_suppressSelectionSignals = false;
}
