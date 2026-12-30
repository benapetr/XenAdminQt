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

#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QList>
#include <QMap>
#include <QSet>

#include "tabpages/basetabpage.h"
#include "navigation/navigationpane.h"
#include "xen/asyncoperation.h"
#include "selectionmanager.h"

class QMenu;

namespace Ui
{
    class MainWindow;
}
class QTreeWidgetItem;
class QTreeWidget;
class QProgressDialog;
class QVBoxLayout;
class QDockWidget;
class QAction;
class QProgressBar;
class QLabel;
class QToolButton;
class QMovie;

class DebugWindow;
class AsyncOperation;

class PlaceholderWidget;
class SettingsManager;
class TitleBar;
class ConnectionProfile;
class ConsolePanel;
class CvmConsolePanel;

class NavigationHistory;
class Command;
class NavigationPane;
class XenCache;
class XenObject;

class MainWindow : public QMainWindow
{
    Q_OBJECT

    public:
        MainWindow(QWidget* parent = nullptr);
        ~MainWindow();

        static MainWindow *instance();
        SelectionManager* GetSelectionManager() const { return m_selectionManager; }

        // Console panel access for snapshot screenshots (C#: Program.MainWindow.ConsolePanel)
        ConsolePanel* GetConsolePanel() const
        {
            return this->m_consolePanel;
        }

        QTreeWidget* GetServerTreeWidget() const;
        //! Returns the currently selected navigation mode from the navigation pane.
        NavigationPane::NavigationMode GetNavigationMode() const;
        void ShowStatusMessage(const QString& message, int timeout = 0);
        void RefreshServerTree();

        // Navigation support for history (matches C# MainWindow methods called by History)
        void SelectObjectInTree(const QString& objectRef, const QString& objectType);
        void SetCurrentTab(const QString& tabName);

        // Update navigation button states (called by NavigationHistory)
        void UpdateHistoryButtons(bool canGoBack, bool canGoForward);
        void SaveServerList();
        //! For the servers that were listed without a password, because the main password wasn't entered
        void LoadUnlockedPasswords();

        //! True if there is any open connection
        bool IsConnected();

        //! Open the folder with the application log files (C# Program.ViewLogFiles)
        static void ViewLogFiles(QWidget* parent);

        //! Show the results of a search in place of the object tabs (C# DoSearch). Takes
        //! ownership of the search.
        void DoSearch(class Search* search);
        //! Show the first search of a .xensearch file (C# DoSearch(filename)); false if unreadable
        bool DoSearch(const QString& fileName);
        //! C# ImportSearchCommand: pick a .xensearch file (unless given) and show its search
        void ImportSearch(QWidget* parent, const QString& fileName = QString());
        //! C# MainWindow.SearchForTag / SearchForFolder (General tab "View tag/folder...")
        void SearchForTag(const QString& tag);
        void SearchForFolder(const QString& path);

    private slots:
        void connectToServer();
        void showAbout();
        void showDebugWindow();
        void showXenCacheExplorer();
        void showOptions();
        void showImportWizard();
        void showExportWizard();
        void showNewNetworkWizard();
        void showNewStorageRepositoryWizard();

        // VM > Send Ctrl+Alt+Del (C# sendCtrlAltDelToolStripMenuItem_Click)
        void sendCADToConsole();

        //! A server that is marked as being in maintenance mode has to be disabled (C# CheckMaintenanceMode)
        void checkMaintenanceMode(const QSharedPointer<class Host>& host);

        void onConnectionStateChanged(XenConnection *conn, bool connected);
        void onCachePopulated();
        void onConnectionAdded(XenConnection* connection);
        void clearConnectionUIState(XenConnection* connection);
        void onConnectionTaskAdded(const QString& taskRef, const QVariantMap& taskData);
        void onConnectionTaskModified(const QString& taskRef, const QVariantMap& taskData);
        void onConnectionTaskDeleted(const QString& taskRef);
        void onTreeItemSelected();
        void showTreeContextMenu(const QPoint& position);
        //! focusConsole: the user switched to the tab, so a console on it takes the keyboard
        void onTabChanged(int index, bool focusConsole);

        // Search functionality
        void onSearchTextChanged(const QString& text);
        void focusSearch();
        //! Rebuilds the consoles after a setting they read on creation changed
        void resetConsoles();

        // NavigationPane events (matches C# MainWindow.navigationPane_* handlers)
        void onNavigationModeChanged(int mode);
        void onNotificationsSubModeChanged(int subMode);
        // Unread counts on the notifications button and sub-mode items
        // (C# XenCenterAlerts_CollectionChanged / UpdateErrorStatusButton)
        void updateAlertsCount();
        void updateEventsErrorCount();
        void onNavigationPaneTreeViewSelectionChanged();
        void onNavigationPaneTreeNodeBeforeSelected();
        void onNavigationPaneTreeNodeClicked();
        void onSearchTabPageSearchChanged();
        void onNavigationPaneTreeNodeRightClicked();
        void onNavigationPaneTreeNodeActivated(QSharedPointer<XenObject> object);
        void onNavigationPaneDragDropCommandActivated(const QString& commandKey);

        // View menu filters (matches C# View menu toggles)
        void onViewTemplatesToggled(bool checked);
        void onViewCustomTemplatesToggled(bool checked);
        void onViewLocalStorageToggled(bool checked);
        void onViewShowHiddenObjectsToggled(bool checked);
        void onViewShowAllServerEventsToggled(bool checked);

        // Cache update handler for refreshing selected object
        void onCacheObjectChanged(QSharedPointer<XenObject> object);
        void onCacheObjectRemoved(QSharedPointer<XenObject> object);

        // XenAPI Message handlers for alert system (matches C# MainWindow.cs line 993 - MessageCollectionChanged)
        void onMessageReceived(const QString& messageRef, const QVariantMap& messageData);
        void onMessageRemoved(const QString& messageRef);

        // SearchTabPage handlers (matches C# SearchPage double-click navigation)
        void onSearchTabPageObjectSelected(const QString& objectType, const QString& objectRef);

        // Operation progress tracking (matches C# History_CollectionChanged pattern)
        void onNewOperation(AsyncOperation* operation);
        void onOperationProgressChanged(int percent);
        void onOperationCompleted();
        void onOperationFailed(const QString& error);
        void onOperationCancelled();
        void finalizeOperation(AsyncOperation* operation, AsyncOperation::OperationState state, const QString& errorMessage = QString());

        // Toolbar navigation (matches C# MainWindow)
        void onBackButton();
        void onForwardButton();

        // Toolbar VM operation buttons (matches C# VM command execution)
        void onStartVMButton();
        void onShutDownButton();
        void onRebootButton();
        void onResumeButton();
        void onSuspendButton();
        void onPauseButton();
        void onUnpauseButton();
        void onForceShutdownButton();
        void onForceRebootButton();

        // Toolbar Host operation buttons
        void onPowerOnHostButton();

        // Toolbar Container operation buttons
        void onStartContainerButton();
        void onStopContainerButton();
        void onRestartContainerButton();
        void onPauseContainerButton();
        void onResumeContainerButton();

        // Menu action slots (Server menu)
        void onReconnectHost();
        void onDisconnectHost();
        void onConnectAllHosts();
        void onDisconnectAllHosts();
        void onRestartToolstack();
        void onReconnectAs();
        void onInstallCertificate();
        void onResetCertificate();
        void onChangeServerPassword();
        void onControlDomainMemory();
        void onForgetSavedPassword();
        void onDestroyServer();
        void onRemoveHost();
        void onMaintenanceMode();
        void onServerProperties();

        // Menu action slots (Pool menu)
        void onNewPool();
        void onDeletePool();
        void onHAConfigure();
        void onHADisable();
        void onDisconnectPool();
        void onPoolProperties();
        void onRotatePoolSecret();
        void onEjectFromPool();
        void onAddServerToPool();

        // Menu action slots (VM menu)
        void onNewVM();
        void onStartShutdownVM();
        void onCopyVM();
        void onMoveVM();
        void onDeleteVM();
        void onDisableChangedBlockTracking();
        void onInstallTools();
        void onVMProperties();
        void onTakeSnapshot();
        void onConvertToTemplate();
        void onExportVM();
        void refreshVmMenu();

        // Menu action slots (Template menu)
        void onNewVMFromTemplate();
        void onInstantVM();
        void onExportTemplate();
        void onDuplicateTemplate();
        void onDeleteTemplate();
        void onTemplateProperties();

        // Menu action slots (Storage menu)
        void onAddVirtualDisk();
        void onAttachVirtualDisk();
        void onDetachSR();
        void onReattachSR();
        void onForgetSR();
        void onDestroySR();
        void onRepairSR();
        void onSetDefaultSR();
        void onNewSR();
        void onStorageProperties();
        void onTrimSR();

        // Menu action slots (Network menu)
        void onNewNetwork();
        void on_actionCheck_for_leaks_triggered();

    private:
        //! Set the title bar text and icon from a notifications sub-mode item, if its page is shown
        //! C# MainMenuBar_MenuActivate: the Console tab is selected and shows a running VM
        bool canSendCADToConsole() const;
        void refreshNotificationsTitle(NavigationPane::NotificationsSubMode mode, bool force = false);
        //! C# SetFiltersLabel: "Filters are ON/OFF" while a notifications page is shown
        void setFiltersLabel();
        static MainWindow *g_instance;

        void updateActions();
        void updateViewMenu(NavigationPane::NavigationMode mode);
        void applyViewSettingsToMenu();
        void applyDebugMenuVisibility();
        void onViewSettingsChanged();
        bool mixedVmTemplateSelection() const;
        void initializeToolbar();                                        // Initialize toolbar buttons matching C# MainWindow.Designer.cs
        void updateToolbarsAndMenus();                                   // Update both toolbar buttons and menu items from Commands (matches C# UpdateToolbars pattern)
        void disableAllOperationButtons();                               // Disable all VM/Host/Container operation buttons

        // Helper methods for toolbar button handlers
        QList<QSharedPointer<class VM>> getSelectedVMs() const;
        QList<QSharedPointer<class Host>> getSelectedHosts() const;

        // Search functionality
        void filterTreeItems(QTreeWidgetItem* item, const QString& searchText);
        bool itemMatchesSearch(QTreeWidgetItem* item, const QString& searchText);

        // Tab management - new system
        void showSelectionOverview(const QList<QTreeWidgetItem*>& items);
        //! Adds the selected object with its current tab to the navigation history
        void addToHistory();
        //! @param selectedTab The tab to select if the object has it, by default the one that was last used
        void showObjectTabs(QSharedPointer<XenObject> xen_obj, BaseTabPage::Type selectedTab = BaseTabPage::Type::Unknown);
        void showSearchPage(XenConnection *connection, class GroupingTag* groupingTag);
        void showSearch(XenConnection* connection, class Search* search);
        void clearTabs();
        void updateTabPages(QSharedPointer<XenObject> xen_obj, BaseTabPage::Type selectedTab);
        void updatePlaceholderVisibility();

        // Get correct tab order for object type (C# GetNewTabPages equivalent)
        QList<BaseTabPage*> getNewTabPages(QSharedPointer<XenObject> xen_obj) const;

        // Settings management
        void saveSettings();
        void loadSettings();
        void restoreConnections();
        void updateConnectionProfileFromCache(XenConnection* connection, XenCache* cache);
        void closeConsoleViewsForVmRef(const QString& vmRef);
        void closeConsoleViewsForConnection(XenConnection* connection);

    protected:
        void closeEvent(QCloseEvent* event) override;

        Ui::MainWindow* ui;

        // Debug window
        DebugWindow* m_debugWindow = nullptr;

        // Title bar widget
        TitleBar* m_titleBar = nullptr;

        // Console panels (matches C# MainWindow fields)
        ConsolePanel* m_consolePanel = nullptr;       // For VM/Host consoles
        CvmConsolePanel* m_cvmConsolePanel = nullptr; // For CVM consoles (XCP-ng)

        // Navigation pane (matches C# MainWindow.navigationPane)
        NavigationPane* m_navigationPane = nullptr;

        // Tab pages
        QList<BaseTabPage*> m_tabPages;

        // Notification pages (matches C# _notificationPages)
        // C# Reference: xenadmin/XenAdmin/MainWindow.cs line 107
        QList<class NotificationsBasePage*> m_notificationPages;

        // Tab container (for notification pages and tabs)
        QWidget* m_tabContainer = nullptr;
        QVBoxLayout* m_tabContainerLayout = nullptr;

        // Search tab page (special handling for grouping tags)
        class SearchTabPage* m_searchTabPage;

        // Placeholder widget
        PlaceholderWidget* m_placeholderWidget;

        // Command map (matches C# CommandToolStripMenuItem pattern)
        QMap<QString, class Command*> m_commands;
        QSet<QString> m_disablingHosts; //!< See checkMaintenanceMode()
        void initializeCommands();
        void connectMenuActions();

        // Toolbar (matches C# ToolStrip)
        QToolBar* m_toolBar = nullptr;
        QToolButton* m_backButton = nullptr;    // QToolButton for dropdown menu support
        QToolButton* m_forwardButton = nullptr; // QToolButton for dropdown menu support
        QMenu* m_createVmFromTemplateMenu = nullptr;
        QMenu* m_resumeOnServerMenu = nullptr;
        QMenu* m_migrateToServerMenu = nullptr;
        QMenu* m_startOnServerMenu = nullptr;
        QMenu* m_addServerToPoolMenu = nullptr;
        class AddSelectedHostToPoolMenu* m_addSelectedHostToPoolMenu = nullptr;
        QMenu* m_removeServerFromPoolMenu = nullptr;

        SelectionManager* m_selectionManager = nullptr;

        // Navigation history (matches C# History static class)
        NavigationHistory* m_navigationHistory = nullptr;

        // Status bar progress (matches C# MainWindow.statusProgressBar)
        QProgressBar* m_statusProgressBar;
        QLabel* m_statusLabel;
        // Status bar count buttons (C# statusButtonProgress/Errors/Alerts), shown when non-zero
        QToolButton* m_statusButtonProgress = nullptr;
        QToolButton* m_statusButtonErrors = nullptr;
        QToolButton* m_statusButtonAlerts = nullptr;
        QMovie* m_statusProgressMovie = nullptr;
        AsyncOperation* m_statusBarAction; // Currently tracked action in status bar

        QSharedPointer<XenObject> m_currentObject;

        // Selection deduplication - prevent multiple API calls for same selection
        QString m_lastSelectedRef;

        //! A search (DoSearch) is shown instead of the selected object's tabs. Not just
        //! the search tab being shown: group nodes show it too (C# MainWindow.SearchMode)
        bool m_searchMode = false;
        void setSearchMode(bool searchMode);
        //! Title bar for the search shown in search mode (C# UpdateHeader)
        void updateSearchTitle();

        // Tab memory - remember last selected tab per object (maps objectRef -> tab type)
        QHash<QString, BaseTabPage::Type> m_selectedTabs;

        //! The page whose OnPageShown() was called last, until it is hidden
        QPointer<BaseTabPage> m_shownPage;
        void hideShownPage();
};

#endif // MAINWINDOW_H
