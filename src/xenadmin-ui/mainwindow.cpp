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

#include <QApplication>
#include <QMessageBox>
#include <QProgressBar>
#include <QLabel>
#include <QTreeWidgetItem>
#include <QItemSelectionModel>
#include <QHeaderView>
#include <QProgressDialog>
#include <QTimer>
#include <QVBoxLayout>
#include <QLabel>
#include <QFont>
#include <QMenu>
#include <QAction>
#include <QToolButton>
#include <QMovie>
#include <QToolBar>
#include <QDebug>
#include <QCloseEvent>
#include <QShortcut>
#include <QLineEdit>
#include <QDateTime>
#include <QDockWidget>
#include <QCursor>
#include <QSet>
#include <QDesktopServices>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QUrl>

#include "mainwindow.h"
#include "ui_mainwindow.h"
#include "dialogs/addserverdialog.h"
#include "dialogs/debugwindow.h"
#include "dialogs/xencacheexplorer.h"
#include "dialogs/aboutdialog.h"
#include "dialogs/certificatewarningdialog.h"
#include "dialogs/roleelevationdialog.h"
#include "dialogs/optionsdialog.h"
#include "dialogs/restoresession/entermainpassworddialog.h"
#include "dialogs/warningdialogs/closexencenterwarningdialog.h"
#include "tabpages/generaltabpage.h"
#include "tabpages/vmstoragetabpage.h"
#include "tabpages/srstoragetabpage.h"
#include "tabpages/physicalstoragetabpage.h"
#include "tabpages/networktabpage.h"
#include "tabpages/nicstabpage.h"
#include "tabpages/gputabpage.h"
#include "tabpages/usbtabpage.h"
#include "tabpages/hatabpage.h"
#include "tabpages/adtabpage.h"
#include "commands/connection/disconnectcommand.h"
#include "tabpages/consoletabpage.h"
#include "tabpages/cvmconsoletabpage.h"
#include "tabpages/snapshotstabpage.h"
#include "tabpages/performancetabpage.h"
#include "tabpages/memorytabpage.h"
#include "tabpages/searchtabpage.h"
#include "tabpages/alertsummarypage.h"
#include "tabpages/eventspage.h"
#include "alerts/alertmanager.h"
#include "alerts/messagealert.h"
#include "xenlib/alerts/iqnalert.h"
#include "ConsoleView/ConsolePanel.h"
#include "placeholderwidget.h"
#include "settingsmanager.h"
#include "xenlib/utils/filelogger.h"
#include "xenlib/xen/hiddenobjects.h"
#include "connectionprofile.h"
#include "navigation/navigationhistory.h"
#include "navigation/navigationpane.h"
#include "navigation/navigationview.h"
#include "network/xenconnectionui.h"
#include "xenlib/xen/actions/host/disablehostaction.h"
#include "xenlib/xen/host.h"
#include "xenlib/xen/role.h"
#include "xenlib/xen/vm.h"
#include "xenlib/xen/network/certificatemanager.h"
#include "xenlib/xencache.h"
#include "xenlib/xen/sr.h"
#include "metricupdater.h"
#include "xenlib/xensearch/search.h"
#include "xenlib/xensearch/searchmarshalling.h"
#include "xenlib/xensearch/groupingtag.h"
#include "xenlib/xensearch/grouping.h"
#include "xenlib/xen/network/connection.h"
#include "xenlib/xen/network/connectionsmanager.h"
#include "operations/operationmanager.h"
#include "xenlib/xen/actions/meddlingaction.h"
#include "commands/contextmenubuilder.h"

// Polymorphic commands (handle VMs and Hosts)
#include "commands/shutdowncommand.h"
#include "commands/rebootcommand.h"

// Host commands
#include "commands/host/reconnecthostcommand.h"
#include "commands/host/disconnecthostcommand.h"
#include "commands/host/connectallhostscommand.h"
#include "commands/host/disconnectallhostscommand.h"
#include "commands/host/restarttoolstackcommand.h"
#include "commands/host/backuphostcommand.h"
#include "commands/host/restorehostfrombackupcommand.h"
#include "commands/host/hostreconnectascommand.h"
#include "commands/host/reboothostcommand.h"
#include "commands/host/shutdownhostcommand.h"
#include "commands/host/poweronhostcommand.h"
#include "commands/host/hostmaintenancemodecommand.h"
#include "commands/host/hostpropertiescommand.h"
#include "commands/host/certificatecommand.h"
#include "commands/host/hostpasswordcommand.h"
#include "commands/host/changehostpasswordcommand.h"
#include "commands/host/changecontroldomainmemorycommand.h"
#include "commands/host/destroyhostcommand.h"
#include "commands/host/removehostcommand.h"
#include "commands/connection/forgetsavedpasswordcommand.h"

// Pool commands
#include "commands/pool/newpoolcommand.h"
#include "commands/pool/deletepoolcommand.h"
#include "commands/pool/haconfigurecommand.h"
#include "commands/pool/drcommands.h"
#include "commands/pool/hadisablecommand.h"
#include "commands/pool/disconnectpoolcommand.h"
#include "commands/pool/poolpropertiescommand.h"
#include "commands/pool/addselectedhosttopoolmenu.h"
#include "commands/pool/removehostfrompoolcommand.h"
#include "commands/pool/addhosttoselectedpoolmenu.h"
#include "commands/pool/poolremoveservermenu.h"
#include "commands/pool/rotatepoolsecretcommand.h"
#include "commands/pool/enabletlsverificationcommand.h"
#include "commands/pool/exportresourcereportcommand.h"

// VM commands
#include "commands/vm/importvmcommand.h"
#include "commands/vm/assigntogroupmenu.h"
#include "commands/vm/exportvmcommand.h"
#include "commands/vm/startvmcommand.h"
#include "commands/vm/stopvmcommand.h"
#include "commands/vm/restartvmcommand.h"
#include "commands/vm/resumevmcommand.h"
#include "commands/vm/suspendvmcommand.h"
#include "commands/vm/pausevmcommand.h"
#include "commands/vm/unpausevmcommand.h"
#include "commands/vm/forceshutdownvmcommand.h"
#include "commands/vm/forcerebootvmcommand.h"
#include "commands/vm/disablechangedblocktrackingcommand.h"
#include "commands/vm/vtpmcommand.h"
#include "commands/vm/vmrecoverymodecommand.h"
#include "commands/vm/vappstartcommand.h"
#include "commands/vm/vappshutdowncommand.h"
#include "commands/vm/clonevmcommand.h"
#include "commands/vm/vmlifecyclecommand.h"
#include "commands/vm/copyvmcommand.h"
#include "commands/vm/movevmcommand.h"
#include "commands/vm/installtoolscommand.h"
#include "commands/vm/deletevmcommand.h"
#include "commands/vm/deletevmsandtemplatescommand.h"
#include "commands/vm/convertvmtotemplatecommand.h"
#include "commands/vm/newvmcommand.h"
#include "commands/vm/vmpropertiescommand.h"
#include "commands/vm/takesnapshotcommand.h"
#include "commands/vm/deletesnapshotcommand.h"
#include "commands/vm/reverttosnapshotcommand.h"

// Template commands
#include "commands/template/createvmfromtemplatecommand.h"
#include "commands/template/newvmfromtemplatecommand.h"
#include "commands/template/instantvmfromtemplatecommand.h"
#include "commands/template/copytemplatecommand.h"
#include "commands/template/deletetemplatecommand.h"
#include "commands/template/exporttemplatecommand.h"
#include "commands/template/templatepropertiescommand.h"

// Storage commands
#include "commands/storage/newsrcommand.h"
#include "commands/storage/repairsrcommand.h"
#include "commands/storage/detachsrcommand.h"
#include "commands/storage/setdefaultsrcommand.h"
#include "commands/storage/storagepropertiescommand.h"
#include "commands/storage/addvirtualdiskcommand.h"
#include "commands/storage/attachvirtualdiskcommand.h"
#include "commands/storage/reattachsrcommand.h"
#include "commands/storage/forgetsrcommand.h"
#include "commands/storage/destroysrcommand.h"
#include "commands/storage/trimsrcommand.h"

// Network commands
#include "commands/network/newnetworkcommand.h"
#include "commands/network/networkpropertiescommand.h"
#include "commands/folder/newfoldercommand.h"
#include "commands/folder/deletefoldercommand.h"
#include "commands/folder/renamefoldercommand.h"
#include "commands/folder/removefromfoldercommand.h"
#include "commands/folder/dragdropintofoldercommand.h"
#include "commands/tag/edittagscommand.h"
#include "commands/tag/deletetagcommand.h"
#include "commands/tag/renametagcommand.h"
#include "commands/tag/dragdroptagcommand.h"

#include "controls/vmoperationmenu.h"
#include "xenlib/xen/actions/meddlingactionmanager.h"
#include "xenlib/xen/actions/gpu/gpuhelpers.h"
#include "xenlib/utils/misc.h"
#include "titlebar.h"

MainWindow *MainWindow::g_instance = nullptr;

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent), ui(new Ui::MainWindow)
{
    MainWindow::g_instance = this;

    this->ui->setupUi(this);

    // Set application icon
    this->setWindowIcon(QIcon(":/icons/app.ico"));

    // Create title bar and integrate it with tab widget
    // We need to wrap the tab widget in a container to add the title bar above it
    this->m_titleBar = new TitleBar(this);

    // Get the splitter and the index where mainTabWidget is located
    QSplitter* splitter = this->ui->centralSplitter;
    int tabWidgetIndex = splitter->indexOf(this->ui->mainTabWidget);

    // Remove the tab widget from the splitter temporarily
    this->ui->mainTabWidget->setParent(nullptr);

    // Create a container widget with vertical layout
    QWidget* tabContainer = new QWidget(this);
    QVBoxLayout* containerLayout = new QVBoxLayout(tabContainer);
    containerLayout->setContentsMargins(0, 0, 0, 0);
    containerLayout->setSpacing(0);

    // Add title bar and tab widget to the container
    containerLayout->addWidget(this->m_titleBar);
    containerLayout->addWidget(this->ui->mainTabWidget);

    // Insert the container back into the splitter at the same position
    splitter->insertWidget(tabWidgetIndex, tabContainer);
    
    // Store the tab container for later use with notification pages
    this->m_tabContainer = tabContainer;
    this->m_tabContainerLayout = containerLayout;

    // Status bar widgets (matches C# MainWindow.statusProgressBar and statusLabel)
    this->m_statusLabel = new QLabel(this);
    this->m_statusProgressBar = new QProgressBar(this);
    this->m_statusProgressBar->setMaximumWidth(200);
    this->m_statusProgressBar->setVisible(false); // Hidden by default
    this->m_statusBarAction = nullptr;

    this->ui->statusbar->addPermanentWidget(this->m_statusLabel);
    this->ui->statusbar->addPermanentWidget(this->m_statusProgressBar);

    // Count buttons (C# statusButtonProgress, statusButtonErrors, statusButtonAlerts):
    // hidden while zero; clicking opens the matching notifications page
    auto makeStatusButton = [this](const QIcon& icon, const QString& toolTip, NavigationPane::NotificationsSubMode mode)
    {
        QToolButton* button = new QToolButton(this);
        button->setAutoRaise(true);
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        button->setIcon(icon);
        button->setToolTip(toolTip);
        // QStatusBar sizes itself to the tallest widget, hidden ones included; a tool button's
        // default height would make the bar taller, so keep it to the label's height
        button->setMaximumHeight(this->m_statusLabel->sizeHint().height() + 4);
        button->setVisible(false);
        connect(button, &QToolButton::clicked, this, [this, mode]()
        {
            this->m_navigationPane->SwitchToNotificationsView(mode);
        });
        this->ui->statusbar->addPermanentWidget(button);
        return button;
    };
    this->m_statusButtonProgress = makeStatusButton(QIcon(":/icons/spinning_frame_0.png"), tr("Tasks in progress"), NavigationPane::Events);
    this->m_statusButtonErrors = makeStatusButton(QIcon(":/icons/notif_events_errors_16.png"), tr("Errors"), NavigationPane::Events);
    this->m_statusButtonAlerts = makeStatusButton(QIcon(":/icons/alert_16.png"), tr("Alerts"), NavigationPane::Alerts);

    // C# animates the progress button with ajax-loader.gif; keep the static frame if GIFs can't be read
    this->m_statusProgressMovie = new QMovie(":/icons/ajax_loader.gif", QByteArray(), this);
    if (this->m_statusProgressMovie->isValid())
    {
        connect(this->m_statusProgressMovie, &QMovie::frameChanged, this, [this]()
        {
            this->m_statusButtonProgress->setIcon(QIcon(this->m_statusProgressMovie->currentPixmap()));
        });
    }

    // Server certificates: trust on first use with the C# unknown/changed certificate prompts
    // (C# SSL.ValidateServerCertificate, Settings.KnownServers, Options > Security)
    CertificateWarningDialog::InstallPromptHandler();

    // Ask for another login when the current role does not allow an action
    RoleElevationDialog::InstallHandler();

    // Connect to OperationManager for progress tracking (matches C# History_CollectionChanged)
    connect(OperationManager::instance(), &OperationManager::newOperation, this, &MainWindow::onNewOperation);
    connect(OperationManager::instance(), &OperationManager::statusMessage, this, &MainWindow::ShowStatusMessage);

    this->m_titleBar->Clear(); // Start with empty title

    // Wire UI to ConnectionsManager (C# model), keep XenLib only as active-connection facade.
    Xen::ConnectionsManager* connMgr = Xen::ConnectionsManager::instance();
    connect(connMgr, &Xen::ConnectionsManager::connectionAdded, this, &MainWindow::onConnectionAdded);
    connect(connMgr, &Xen::ConnectionsManager::connectionRemoved, this, &MainWindow::clearConnectionUIState);

    // Get NavigationPane from UI (matches C# MainWindow.navigationPane)
    this->m_navigationPane = this->ui->navigationPane;

    // Connect NavigationPane events (matches C# MainWindow.navigationPane_* event handlers)
    connect(this->m_navigationPane, &NavigationPane::navigationModeChanged, this, &MainWindow::onNavigationModeChanged);
    connect(this->m_navigationPane, &NavigationPane::notificationsSubModeChanged, this, &MainWindow::onNotificationsSubModeChanged);
    connect(this->m_navigationPane, &NavigationPane::treeViewSelectionChanged, this, &MainWindow::onNavigationPaneTreeViewSelectionChanged);
    connect(this->m_navigationPane, &NavigationPane::treeNodeBeforeSelected, this, &MainWindow::onNavigationPaneTreeNodeBeforeSelected);
    connect(this->m_navigationPane, &NavigationPane::treeNodeClicked, this, &MainWindow::onNavigationPaneTreeNodeClicked);
    connect(this->m_navigationPane, &NavigationPane::treeNodeRightClicked, this, &MainWindow::onNavigationPaneTreeNodeRightClicked);
    connect(this->m_navigationPane, &NavigationPane::treeNodeActivated, this, &MainWindow::onNavigationPaneTreeNodeActivated);
    connect(this->m_navigationPane, &NavigationPane::dragDropCommandActivated, this, &MainWindow::onNavigationPaneDragDropCommandActivated);
    connect(this->m_navigationPane, &NavigationPane::connectToServerRequested, this, &MainWindow::connectToServer);

    // Search results change together with the tree
    connect(this->m_navigationPane, &NavigationPane::treeViewRefreshed, this, [this]()
    {
        if (this->m_searchTabPage && this->ui->mainTabWidget->currentWidget() == this->m_searchTabPage)
            this->m_searchTabPage->buildList();
    });

    // C# WinformsXenAdminConfigProvider.HideObject/ShowObject call RequestRefreshTreeView; the
    // list changes on action threads, so the refresh is queued to the GUI thread
    connect(HiddenObjects::instance(), &HiddenObjects::Changed, this, [this]()
    {
        if (this->m_navigationPane)
            this->m_navigationPane->RequestRefreshTreeView();
    }, Qt::QueuedConnection);

    // Unread counts for the notifications button and sub-mode items
    // C# Reference: Alert.RegisterAlertCollectionChanged / History.CollectionChanged
    connect(XenLib::AlertManager::instance(), &XenLib::AlertManager::collectionChanged, this, &MainWindow::updateAlertsCount);
    connect(OperationManager::instance(), &OperationManager::recordAdded, this, &MainWindow::updateEventsErrorCount);
    connect(OperationManager::instance(), &OperationManager::recordUpdated, this, &MainWindow::updateEventsErrorCount);
    connect(OperationManager::instance(), &OperationManager::recordRemoved, this, &MainWindow::updateEventsErrorCount);
    this->updateAlertsCount();
    this->updateEventsErrorCount();

    // Get tree widget from NavigationPane's NavigationView for legacy code compatibility
    // TODO: Refactor to use NavigationPane API instead of direct tree access
    auto* navView = this->m_navigationPane->GetNavigationView();
    if (navView)
    {
        QTreeWidget* treeWidget = navView->TreeWidget();
        if (treeWidget)
        {
            // Enable context menus
            treeWidget->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(treeWidget, &QTreeWidget::customContextMenuRequested, this, &MainWindow::showTreeContextMenu);
        }
    }

    this->m_selectionManager = new SelectionManager(this, this);
    connect(this->m_selectionManager, &SelectionManager::SelectionChanged, this, &MainWindow::updateToolbarsAndMenus);

    // Connect tab change signal to notify tab pages
    connect(this->ui->mainTabWidget, &QTabWidget::currentChanged, this, [this](int index) { this->onTabChanged(index, true); });

    // C# Default_SettingChanging: consoles are rebuilt when the RDP switching setting changes
    connect(&SettingsManager::instance(), &SettingsManager::settingsChanged, this, [this](const QString& key)
    {
        if (key == "Console/AutoSwitchToRDP")
            this->resetConsoles();
    });

    // Create Ctrl+F shortcut for search
    QShortcut* searchShortcut = new QShortcut(QKeySequence("Ctrl+F"), this);
    connect(searchShortcut, &QShortcut::activated, this, &MainWindow::focusSearch);

    // Set splitter proportions
    QList<int> sizes = {250, 550};
    this->ui->centralSplitter->setSizes(sizes);

    // Initialize debug window and message handler
    this->m_debugWindow = new DebugWindow(this);
    DebugWindow::installDebugHandler();

    // C# viewApplicationLogToolStripMenuItem ("View {0} &Log Files")
    this->ui->viewApplicationLogAction->setText(tr("View %1 &Log Files").arg(QCoreApplication::applicationName()));
    connect(this->ui->viewApplicationLogAction, &QAction::triggered, this, [this]() { MainWindow::ViewLogFiles(this); });

    // Create console panels (matches C# MainWindow.cs lines 85-86)
    // - ConsolePanel for VM/Host consoles (shown in TabPageConsole)
    // - CvmConsolePanel for SR driver domain consoles (shown in TabPageCvmConsole)
    this->m_consolePanel = new ConsolePanel(this);
    this->m_cvmConsolePanel = new CvmConsolePanel(this);

    // Initialize tab pages (without parent - they will be parented to QTabWidget when added)
    // Order matches C# MainWindow.Designer.cs lines 326-345
    // Note: We don't implement all C# tabs yet (Home, WLB, Docker)
    this->m_tabPages.append(new GeneralTabPage()); // C#: TabPageGeneral
    // Console tabs are added below after initialization
    this->m_tabPages.append(new VMStorageTabPage()); // C#: TabPageStorage (Virtual Disks for VMs)
    this->m_tabPages.append(new SrStorageTabPage()); // C#: TabPageSR (for SRs)
    this->m_tabPages.append(new PhysicalStorageTabPage()); // C#: TabPagePhysicalStorage (for Hosts/Pools)
    this->m_tabPages.append(new NetworkTabPage());     // C#: TabPageNetwork
    this->m_tabPages.append(new NICsTabPage());        // C#: TabPageNICs
    this->m_tabPages.append(new PerformanceTabPage()); // C#: TabPagePerformance
    this->m_tabPages.append(new GpuTabPage());         // C#: TabPageGPU
    this->m_tabPages.append(new HATabPage());          // C#: TabPageHA
    this->m_tabPages.append(new SnapshotsTabPage()); // C#: TabPageSnapshots
    // WLB - not implemented yet
    // Docker pages - not implemented yet
    this->m_tabPages.append(new UsbTabPage());         // C#: TabPageUSB
    this->m_tabPages.append(new MemoryTabPage());  // In C# this is called "Ballooning"
    this->m_tabPages.append(new AdTabPage());      // C#: TabPageAD ("Active Directory Users")
    AdTabPage::DisconnectConnection = [this](XenConnection* connection)
    {
        DisconnectCommand(this, connection, false).Run();
    };

    // Create console tab and wire up ConsolePanel (matches C# AddTabContents line 186)
    ConsoleTabPage* consoleTab = new ConsoleTabPage();
    consoleTab->SetConsolePanel(this->m_consolePanel);
    this->m_tabPages.append(consoleTab);

    // Create CVM console tab and wire up CvmConsolePanel (matches C# AddTabContents line 187)
    CvmConsoleTabPage* cvmConsoleTab = new CvmConsoleTabPage();
    cvmConsoleTab->setConsolePanel(this->m_cvmConsolePanel);
    this->m_tabPages.append(cvmConsoleTab);

    // Create search tab page (matches C# TabPageSearch)
    // This is shown when clicking grouping tags in Objects view
    SearchTabPage* searchTab = new SearchTabPage();
    this->m_searchTabPage = searchTab;

    this->m_tabPages.append(searchTab);

    // Connect SearchTabPage objectSelected signal to navigate to that object
    connect(searchTab, &SearchTabPage::objectSelected, this, &MainWindow::onSearchTabPageObjectSelected);
    connect(searchTab, &SearchTabPage::searchChanged, this, &MainWindow::onSearchTabPageSearchChanged);

    // Initialize notification pages (matches C# _notificationPages initialization)
    // C# Reference: xenadmin/XenAdmin/MainWindow.Designer.cs lines 304-306
    // In C#: splitContainer1.Panel2.Controls.Add(this.alertPage);
    // These pages are shown in the same area as tabs (Panel2 of the main splitter)
    AlertSummaryPage* alertPage = new AlertSummaryPage(this);
    this->m_notificationPages.append(alertPage);

    EventsPage* eventsPage = new EventsPage(this);
    this->m_notificationPages.append(eventsPage);

    // Add notification pages to the tab container (same area as tabs)
    // They will be shown/hidden based on notifications sub-mode selection
    // In C#, all pages are added to Panel2 and visibility is controlled
    this->m_tabContainerLayout->addWidget(alertPage);
    this->m_tabContainerLayout->addWidget(eventsPage);
    alertPage->hide();
    eventsPage->hide();

    // C# OnShown: page.FiltersChanged += NotificationsPage_FiltersChanged
    for (NotificationsBasePage* page : this->m_notificationPages)
        connect(page, &NotificationsBasePage::filtersChanged, this, &MainWindow::setFiltersLabel);

    // Create placeholder widget
    this->m_placeholderWidget = new PlaceholderWidget();

    // Initialize commands (matches C# SelectionManager.BindTo pattern)
    this->initializeCommands();

    // Initialize toolbar (matches C# MainWindow.Designer.cs ToolStrip)
    this->initializeToolbar();

    this->connectMenuActions();

    this->updateToolbarsAndMenus(); // Set initial toolbar and menu states (matches C# UpdateToolbars)

    // Initialize navigation history (matches C# History static class)
    this->m_navigationHistory = new NavigationHistory(this, this);

    qDebug() << "XenAdmin Qt: Application initialized successfully";
    qInfo() << "XenAdmin Qt: Debug console available via View -> Debug Console (F12)";

    this->updateActions();

    // Show placeholder initially since we have no tabs yet
    this->updatePlaceholderVisibility();

    qDebug() << "Preferences stored at:" << SettingsManager::instance().GetFileName();

    // Load saved settings
    this->loadSettings();

    // Restore saved connections
    this->restoreConnections();
}

MainWindow::~MainWindow()
{
    MainWindow::g_instance = nullptr;

    // Cleanup debug handler
    DebugWindow::uninstallDebugHandler();

    // Clean up tab pages
    qDeleteAll(this->m_tabPages);
    this->m_tabPages.clear();

    delete this->ui;
}

MainWindow *MainWindow::instance()
{
    return MainWindow::g_instance;
}

void MainWindow::updateActions()
{
    // Update toolbar and menu states (matches C# UpdateToolbars)
    this->updateToolbarsAndMenus();
}

bool MainWindow::mixedVmTemplateSelection() const
{
    if (!this->m_selectionManager)
        return false;

    bool hasTemplate = false;
    bool hasVm = false;
    const QList<QSharedPointer<XenObject>> objects = this->m_selectionManager->SelectedObjects();
    for (const QSharedPointer<XenObject>& obj : objects)
    {
        if (!obj || obj->GetObjectType() != XenObjectType::VM)
            continue;

        QSharedPointer<VM> vm = qSharedPointerDynamicCast<VM>(obj);
        if (!vm)
            continue;

        if (vm->IsTemplate())
            hasTemplate = true;
        else
            hasVm = true;

        if (hasTemplate && hasVm)
            return true;
    }

    return false;
}

void MainWindow::connectToServer()
{
    AddServerDialog dialog(nullptr, false, this);
    if (dialog.exec() != QDialog::Accepted)
        return;

    QString hostname;
    int port = 443;
    Misc::ParseHostnamePort(dialog.serverInput(), hostname, port);

    XenConnection* connection = new XenConnection(nullptr);
    Xen::ConnectionsManager::instance()->AddConnection(connection);

    connection->SetHostname(hostname);
    connection->SetPort(port);
    connection->SetUsername(dialog.username());
    connection->SetPassword(dialog.password());
    connection->SetExpectPasswordIsCorrect(false);
    connection->SetFromDialog(true);

    XenConnectionUI::BeginConnect(connection, true, this, false);
}

void MainWindow::showAbout()
{
    AboutDialog dialog(this);
    dialog.exec();
}

void MainWindow::showDebugWindow()
{
    if (this->m_debugWindow)
    {
        this->m_debugWindow->show();
        this->m_debugWindow->raise();
        this->m_debugWindow->activateWindow();
    }
}

void MainWindow::showXenCacheExplorer()
{
    XenCacheExplorer* explorer = new XenCacheExplorer(this);
    explorer->setAttribute(Qt::WA_DeleteOnClose);
    explorer->show();
}

/**
 * @brief Send Ctrl+Alt+Delete to the active console (VNC or RDP)
 * Reference: C# MainWindow.sendCtrlAltDelToolStripMenuItem_Click
 */
void MainWindow::sendCADToConsole()
{
    if (this->m_consolePanel && this->canSendCADToConsole())
        this->m_consolePanel->SendCAD();
}

bool MainWindow::canSendCADToConsole() const
{
    // C#: (TheTabControl.SelectedTab == TabPageConsole) && FirstIsRealVM && !Locked && Running
    if (!this->m_consolePanel || !this->ui->mainTabWidget->isVisible())
        return false;

    const BaseTabPage* currentTab = qobject_cast<const BaseTabPage*>(this->ui->mainTabWidget->currentWidget());
    if (!currentTab || currentTab->GetType() != BaseTabPage::Type::Console)
        return false;

    const QList<QSharedPointer<XenObject>> selection = this->m_selectionManager
        ? this->m_selectionManager->SelectedObjects()
        : QList<QSharedPointer<XenObject>>();
    const QSharedPointer<VM> vm = selection.isEmpty() ? QSharedPointer<VM>() : qSharedPointerDynamicCast<VM>(selection.first());
    return vm && vm->IsRealVM() && !vm->IsLocked() && vm->GetPowerState() == "Running";
}

void MainWindow::showOptions()
{
    // Matches C# MainWindow showing OptionsDialog
    const bool wasLocked = SettingsManager::instance().ArePasswordsLocked();
    OptionsDialog dialog(this);
    if (dialog.exec() == QDialog::Accepted)
    {
        // Before the list is saved, which would drop the passwords the connections don't have
        if (wasLocked && !SettingsManager::instance().ArePasswordsLocked())
            this->LoadUnlockedPasswords();
        this->SaveServerList(); // C# SaveAndRestoreOptionsPage.SaveEverything

        // Settings were saved, apply menu visibility changes immediately.
        this->applyViewSettingsToMenu();
        this->applyDebugMenuVisibility();
    }
}

void MainWindow::showImportWizard()
{
    qDebug() << "MainWindow: Showing Import Wizard";

    // Use the ImportVMCommand to show the wizard
    ImportVMCommand importCmd(this);
    importCmd.Run();
}

void MainWindow::showExportWizard()
{
    qDebug() << "MainWindow: Showing Export Wizard";

    ExportVMCommand exportCmd(this);
    exportCmd.Run();
}

void MainWindow::showNewNetworkWizard()
{
    qDebug() << "MainWindow: Showing New Network Wizard";

    NewNetworkCommand newNetCmd(this);
    newNetCmd.Run();
}

void MainWindow::showNewStorageRepositoryWizard()
{
    qDebug() << "MainWindow: Showing New Storage Repository Wizard";

    NewSRCommand newSRCmd(this);
    newSRCmd.Run();
}

void MainWindow::onConnectionStateChanged(XenConnection *conn, bool connected)
{
    this->updateActions();

    if (connected)
    {
        qDebug() << "XenAdmin Qt: Successfully connected to Xen server";
        this->ui->statusbar->showMessage("Connected", 2000);

        // Note: Tree refresh happens in onCachePopulated() after initial data load
        // Don't refresh here - cache is empty at this point

        // Trigger task rehydration after successful reconnect
        auto* rehydrationMgr = OperationManager::instance()->GetMeddlingActionManager();
        if (rehydrationMgr && conn)
        {
            rehydrationMgr->rehydrateTasks(conn);
        }
    } else
    {
        qDebug() << "XenAdmin Qt: Disconnected from Xen server";
        this->ui->statusbar->showMessage("Disconnected", 2000);
        // The selected object may belong to another server
        if (this->m_currentObject && this->m_currentObject->GetConnection() == conn)
        {
            this->m_lastSelectedRef.clear(); // Its tabs must be shown again when it is back
            if (!this->m_searchMode)
                this->clearTabs();
        }
        if (this->m_navigationPane)
        {
            this->m_navigationPane->RequestRefreshTreeView();
        }
        this->updatePlaceholderVisibility();
    }
}

void MainWindow::onCachePopulated()
{
    XenConnection* connection = qobject_cast<XenConnection*>(sender());

    if (!connection)
    {
        qDebug() << "MainWindow::onCachePopulated(): nullptr XenConnection";
        return;
    }

    qDebug() << "MainWindow: Cache populated, refreshing tree view";
    XenCache* cache = connection->GetCache();
    qDebug() << "MainWindow: Cache counts"
             << "hosts=" << cache->Count(XenObjectType::Host)
             << "pools=" << cache->Count(XenObjectType::Pool)
             << "vms=" << cache->Count(XenObjectType::VM)
             << "srs=" << cache->Count(XenObjectType::SR);

    this->updateConnectionProfileFromCache(connection, cache);

    // C# MainWindow.connection_ConnectionStateChanged: check servers' IQNs when iSCSI is in use
    const QList<XenConnection*> connections = Xen::ConnectionsManager::instance()->GetAllConnections();
    if (XenLib::IqnAlert::IsIscsiUsed(connections))
        XenLib::IqnAlert::PerformCheck(connections);

    for (const QSharedPointer<Host>& host : cache->GetAll<Host>(XenObjectType::Host))
        this->checkMaintenanceMode(host);

    // The messages that were already there; MessageReceived is only about new ones
    XenLib::MessageAlert::AddMessages(connection, cache->GetAllData(XenObjectType::Message));

    // Refresh tree now that cache has data
    if (this->m_navigationPane)
        this->m_navigationPane->RequestRefreshTreeView();

    EnableTlsVerificationCommand::OfferAfterConnecting(this, connection);

    // Start MetricUpdater to begin fetching RRD performance metrics
    // C# Equivalent: MetricUpdater.Start() called after connection established
    // C# Reference: xenadmin/XenModel/XenConnection.cs line 780

    if (connection->GetMetricUpdater())
    {
        qDebug() << "MainWindow: Starting MetricUpdater for performance metrics";
        connection->GetMetricUpdater()->start();
    }
}

void MainWindow::checkMaintenanceMode(const QSharedPointer<Host>& host)
{
    if (!host || !host->IsLive() || !host->MaintenanceMode() || !host->IsEnabled())
        return;

    // Nobody asked for this, so a user who may not do it isn't asked for another login
    if (this->m_disablingHosts.contains(host->OpaqueRef()) || !Role::SessionCanPerform(host->GetConnection(), {"host.disable", "host.remove_from_other_config"}))
        return;

    const QString ref = host->OpaqueRef();
    this->m_disablingHosts.insert(ref);
    DisableHostAction* action = new DisableHostAction(host);
    connect(action, &AsyncOperation::stateChanged, this, [this, action, ref]()
    {
        if (action->GetState() > AsyncOperation::Running)
            this->m_disablingHosts.remove(ref);
    });
    action->RunAsync(true);
}

void MainWindow::onConnectionAdded(XenConnection* connection)
{
    if (!connection)
        return;

    XenConnection *conn = connection;

    connect(connection, &XenConnection::ConnectionResult, this, [this, conn](bool connected, const QString&)
    {
        this->onConnectionStateChanged(conn, connected);
    });
    connect(connection, &XenConnection::ConnectionClosed, this, [this, conn]()
    {
        this->onConnectionStateChanged(conn, false);
    });
    connect(connection, &XenConnection::ConnectionLost, this, [this, conn]()
    {
        this->onConnectionStateChanged(conn, false);
    });
    connect(connection, &XenConnection::ConnectionMessageChanged, this, [this](const QString&)
    {
        if (this->m_navigationPane)
            this->m_navigationPane->RequestRefreshTreeView();
    });

    connect(connection, &XenConnection::CachePopulated, this, &MainWindow::onCachePopulated);
    connect(connection->GetCache(), &XenCache::objectChanged, this, &MainWindow::onCacheObjectChanged);
    connect(connection->GetCache(), &XenCache::objectRemoved, this, &MainWindow::onCacheObjectRemoved);
    connect(connection, &XenConnection::ClearingCache, this, [this, conn]()
    {
        this->closeConsoleViewsForConnection(conn);
        XenLib::AlertManager::instance()->RemoveAlerts(conn);
    });
    connect(connection, &XenConnection::TaskAdded, this, &MainWindow::onConnectionTaskAdded);
    connect(connection, &XenConnection::TaskModified, this, &MainWindow::onConnectionTaskModified);
    connect(connection, &XenConnection::TaskDeleted, this, &MainWindow::onConnectionTaskDeleted);
    connect(connection, &XenConnection::MessageReceived, this, &MainWindow::onMessageReceived);
    connect(connection, &XenConnection::MessageRemoved, this, &MainWindow::onMessageRemoved);
}

void MainWindow::clearConnectionUIState(XenConnection* connection)
{
    if (!connection)
        return;

    XenLib::AlertManager::instance()->RemoveAlerts(connection);

    const bool currentObjectUsesConnection = this->m_currentObject && this->m_currentObject->GetConnection() == connection;
    bool visibleTabObjectCleared = false;

    for (BaseTabPage* tabPage : this->m_tabPages)
    {
        if (!tabPage || !tabPage->HasObjectFromConnection(connection))
            continue;

        if (this->ui->mainTabWidget->indexOf(tabPage) >= 0)
            visibleTabObjectCleared = true;

        tabPage->ClearObjectIfFromConnection(connection);
    }

    if (!currentObjectUsesConnection && !visibleTabObjectCleared)
        return;

    if (currentObjectUsesConnection)
    {
        this->m_currentObject.clear();
        this->m_lastSelectedRef.clear();
        this->m_titleBar->Clear();
    }

    this->clearTabs();
    this->updatePlaceholderVisibility();
    this->updateToolbarsAndMenus();
}

void MainWindow::closeConsoleViewsForVmRef(const QString& vmRef)
{
    if (vmRef.isEmpty())
        return;

    if (this->m_consolePanel)
        this->m_consolePanel->CloseVncForSource(vmRef);

    if (this->m_cvmConsolePanel)
        this->m_cvmConsolePanel->CloseVncForSource(vmRef);
}

void MainWindow::closeConsoleViewsForConnection(XenConnection* connection)
{
    if (this->m_consolePanel)
        this->m_consolePanel->CloseViewsForConnection(connection);

    if (this->m_cvmConsolePanel)
        this->m_cvmConsolePanel->CloseViewsForConnection(connection);
}

void MainWindow::onConnectionTaskAdded(const QString& taskRef, const QVariantMap& taskData)
{
    auto* rehydrationMgr = OperationManager::instance()->GetMeddlingActionManager();
    XenConnection* connection = qobject_cast<XenConnection*>(sender());
    if (rehydrationMgr && connection)
        rehydrationMgr->handleTaskAdded(connection, taskRef, taskData);
}

void MainWindow::onConnectionTaskModified(const QString& taskRef, const QVariantMap& taskData)
{
    auto* rehydrationMgr = OperationManager::instance()->GetMeddlingActionManager();
    XenConnection* connection = qobject_cast<XenConnection*>(sender());
    if (rehydrationMgr && connection)
        rehydrationMgr->handleTaskUpdated(connection, taskRef, taskData);
}

void MainWindow::onConnectionTaskDeleted(const QString& taskRef)
{
    auto* rehydrationMgr = OperationManager::instance()->GetMeddlingActionManager();
    XenConnection* connection = qobject_cast<XenConnection*>(sender());
    if (rehydrationMgr && connection)
        rehydrationMgr->handleTaskRemoved(connection, taskRef);
}

void MainWindow::onTreeItemSelected()
{
    QList<QTreeWidgetItem*> selectedItems = this->GetServerTreeWidget()->selectedItems();
    if (selectedItems.isEmpty())
    {
        this->ui->statusbar->showMessage("Ready", 2000);
        this->clearTabs();
        this->updatePlaceholderVisibility();
        this->m_titleBar->Clear();
        this->m_lastSelectedRef.clear(); // Clear selection tracking

        // Update both toolbar and menu from Commands (matches C# UpdateToolbars)
        this->updateToolbarsAndMenus();
        return;
    }

    if (selectedItems.size() > 1)
    {
        this->showSelectionOverview(selectedItems);
        return;
    }

    QTreeWidgetItem* item = selectedItems.first();
    QString itemText = item->text(0);
    QVariant itemData = item->data(0, Qt::UserRole);
    QIcon itemIcon = item->icon(0);
    
    // Extract object type and ref from QSharedPointer<XenObject>
    QString objectType;
    QString objectRef;
    XenConnection *connection = nullptr;
    
    this->m_currentObject = itemData.value<QSharedPointer<XenObject>>();
    if (this->m_currentObject)
    {
        objectType = this->m_currentObject->GetObjectTypeName();
        objectRef = this->m_currentObject->OpaqueRef();
        connection = this->m_currentObject->GetConnection();
    } else if (itemData.canConvert<XenConnection*>())
    {
        // Disconnected server - handle specially
        objectType = "disconnected_host";
        objectRef = QString();
    }

    // Check if this is a GroupingTag node (matches C# MainWindow.SwitchToTab line 1718)
    // GroupingTag is stored in Qt::UserRole + 3
    QVariant groupingTagVar = item->data(0, Qt::UserRole + 3);
    if (GroupingTag::FromVariant(groupingTagVar))
    {
        GroupingTag* groupingTag = GroupingTag::FromVariant(groupingTagVar);
        if (groupingTag)
        {
            // Show SearchTabPage with results for this grouping
            // Matches C# MainWindow.cs line 1771: SearchPage.Search = Search.SearchForNonVappGroup(...)
            this->showSearchPage(connection, groupingTag);
            this->m_titleBar->SetTitle(itemText, itemIcon);
            this->m_lastSelectedRef.clear(); // The object shown before needs its tabs again when it is selected
            return;
        }
    }

    // Update title bar with selected object (matches C# NameWithLocation)
    QString titleText = itemText;
    if (this->m_currentObject)
    {
        const QString nameWithLocation = this->m_currentObject->GetNameWithLocation();
        if (!nameWithLocation.isEmpty())
            titleText = nameWithLocation;
    }
    // C#: in the folder and tag views, only if it is clear which server the object belongs to
    bool belongsToServer = false;
    for (QTreeWidgetItem* ancestor = item; ancestor && !belongsToServer; ancestor = ancestor->parent())
    {
        const QSharedPointer<XenObject> object = ancestor->data(0, Qt::UserRole).value<QSharedPointer<XenObject>>();
        belongsToServer = object && (object->GetObjectType() == XenObjectType::Pool || object->GetObjectType() == XenObjectType::Host);
    }
    this->m_titleBar->SetTitle(titleText, itemIcon, belongsToServer ? connection : nullptr);

    if (this->m_currentObject && connection)
    {
        // Prevent duplicate API calls for same selection
        // This fixes the double-call issue when Qt emits itemSelectionChanged multiple times
        if (objectRef == this->m_lastSelectedRef && !objectRef.isEmpty())
        {
            //qDebug() << "MainWindow::onTreeItemSelected - Same object already selected, skipping duplicate API call";
            // It may have other tabs now, for example because the server went down
            QList<BaseTabPage*> shownTabs;
            for (int i = 0; i < this->ui->mainTabWidget->count(); ++i)
            {
                if (BaseTabPage* page = qobject_cast<BaseTabPage*>(this->ui->mainTabWidget->widget(i)))
                    shownTabs.append(page);
            }
            if (!this->m_searchMode && shownTabs != this->getNewTabPages(this->m_currentObject))
            {
                const BaseTabPage* current = qobject_cast<BaseTabPage*>(this->ui->mainTabWidget->currentWidget());
                const BaseTabPage::Type type = current ? current->GetType() : BaseTabPage::Type::Unknown;
                this->m_navigationPane->SaveAndRestoreTreeViewFocus([this, type]() { this->showObjectTabs(this->m_currentObject, type); });
            }
            return;
        }

        this->m_lastSelectedRef = objectRef;

        this->ui->statusbar->showMessage("Selected: " + itemText + " (Ref: " + objectRef + ")", 5000);

        // Update both toolbar and menu from Commands (matches C# UpdateToolbars)
        this->updateToolbarsAndMenus();

        // Keep keyboard navigation in the tree when the tabs change (C# UpdateToolbars)
        this->m_navigationPane->SaveAndRestoreTreeViewFocus([this]() { this->showObjectTabs(this->m_currentObject); });

        this->addToHistory();
    } else
    {
        this->ui->statusbar->showMessage("Selected: " + itemText, 3000);
        this->clearTabs();
        this->updatePlaceholderVisibility();
        this->m_lastSelectedRef.clear(); // Clear selection tracking

        // Update both toolbar and menu from Commands (matches C# UpdateToolbars)
        this->updateToolbarsAndMenus();
    }
}

// C# GetNewTabPages with several objects: only the search page, with the pool or standalone server that all of them
// belong to, or with everything
void MainWindow::showSelectionOverview(const QList<QTreeWidgetItem*>& items)
{
    XenConnection* common = nullptr;
    for (QTreeWidgetItem* item : items)
    {
        const QSharedPointer<XenObject> object = item->data(0, Qt::UserRole).value<QSharedPointer<XenObject>>();
        XenConnection* connection = object ? object->GetConnection() : nullptr;
        if (item == items.first())
            common = connection;
        else if (connection != common)
            common = nullptr;
        if (!common)
            break;
    }

    this->m_currentObject.clear();
    this->m_titleBar->SetTitle(tr("%1 objects selected").arg(items.size()));
    this->updateToolbarsAndMenus();

    // The page only changes with the server, and the tree reports the same selection after each refresh
    const QString shown = QStringLiteral("several:%1").arg(reinterpret_cast<quintptr>(common));
    if (shown == this->m_lastSelectedRef)
        return;
    this->m_lastSelectedRef = shown;

    QStringList refs, types;
    QSharedPointer<XenObject> top;
    if (common)
    {
        top = common->GetCache()->GetPool();
        if (!top && common->GetCache()->GetPoolOfOne())
            top = common->GetCache()->GetPoolOfOne()->GetMasterHost();
    }
    if (top)
    {
        refs.append(top->OpaqueRef());
        types.append(top->GetObjectTypeName());
    }
    this->m_navigationPane->SaveAndRestoreTreeViewFocus([&]() { this->showSearch(common, Search::SearchFor(refs, types, common)); });
}

void MainWindow::addToHistory()
{
    const BaseTabPage* page = qobject_cast<BaseTabPage*>(this->ui->mainTabWidget->currentWidget());
    const QList<QTreeWidgetItem*> items = this->GetServerTreeWidget()->selectedItems();
    if (!this->m_navigationHistory || this->m_searchMode || !this->m_currentObject || !page || items.isEmpty())
        return;

    const QString tab = this->ui->mainTabWidget->tabText(this->ui->mainTabWidget->currentIndex());
    this->m_navigationHistory->newHistoryItem(HistoryItemPtr(new XenModelObjectHistoryItem(
        this->m_currentObject->OpaqueRef(), this->m_currentObject->GetObjectTypeName(), items.first()->text(0), items.first()->icon(0), tab)));
}

void MainWindow::showObjectTabs(QSharedPointer<XenObject> xen_obj, BaseTabPage::Type selectedTab)
{
    this->clearTabs();
    this->updateTabPages(xen_obj, selectedTab);
    this->updatePlaceholderVisibility();
}

// C# Equivalent: MainWindow.SwitchToTab(TabPageSearch) with SearchPage.Search = Search.SearchForNonVappGroup(...)
// C# Reference: xenadmin/XenAdmin/MainWindow.cs lines 1771-1775
// Shared by group overviews and DoSearch: the search page alone replaces the object tabs
void MainWindow::showSearch(XenConnection* connection, Search* search)
{
    if (!this->m_searchTabPage || !search)
    {
        delete search;
        return;
    }

    if (!connection)
    {
        Xen::ConnectionsManager* connMgr = Xen::ConnectionsManager::instance();
        const QList<XenConnection*> connections = connMgr ? connMgr->GetAllConnections() : QList<XenConnection*>();
        for (XenConnection* candidate : connections)
        {
            if (candidate && candidate->GetCache())
            {
                connection = candidate;
                break;
            }
        }
    }

    this->m_searchTabPage->SetObject(QSharedPointer<XenObject>(new XenObject(connection, QString())));
    this->m_searchTabPage->setSearch(search); // SearchTabPage takes ownership

    this->clearTabs();
    this->ui->mainTabWidget->addTab(this->m_searchTabPage, this->m_searchTabPage->GetTitle());
    this->updatePlaceholderVisibility();
}

void MainWindow::DoSearch(Search* search)
{
    if (!search)
        return;

    // C# DoSearch: a history entry for the search, then search mode
    if (this->m_navigationHistory)
        this->m_navigationHistory->newHistoryItem(HistoryItemPtr(new SearchHistoryItem(search)));

    this->setSearchMode(true);

    // Tags and folders span all connections, so no particular connection is preferred
    this->showSearch(nullptr, search);
    this->updateSearchTitle();
}

void MainWindow::setSearchMode(bool searchMode)
{
    // C# MainWindow.SearchMode
    if (this->m_searchMode == searchMode)
        return;

    this->m_searchMode = searchMode;
    if (this->m_navigationPane)
        this->m_navigationPane->SetInSearchMode(searchMode);
    this->updateToolbarsAndMenus();
}

void MainWindow::updateSearchTitle()
{
    // C# UpdateHeader in search mode: the search's name and icon
    Search* search = this->m_searchTabPage ? this->m_searchTabPage->getSearch() : nullptr;
    if (!this->m_searchMode || !search)
        return;

    const QString name = search->GetName().isEmpty() ? tr("Search") : search->GetName();
    this->m_titleBar->SetTitle(name, QIcon(search->IsDefaultSearch() ? ":/icons/default_search_16.png" : ":/icons/search_16.png"));
}

void MainWindow::onNavigationPaneTreeNodeBeforeSelected()
{
    // C# navigationPane_TreeNodeBeforeSelected: selecting a node leaves search mode
    this->setSearchMode(false);
}

void MainWindow::onNavigationPaneTreeNodeClicked()
{
    // C# navigationPane_TreeNodeClicked: clicking the node that is already selected
    // leaves search mode and shows its tabs again
    if (!this->m_searchMode)
        return;

    this->setSearchMode(false);
    this->m_lastSelectedRef.clear(); // the same object, but its tabs must be shown again
    this->onTreeItemSelected();
}

void MainWindow::onSearchTabPageSearchChanged()
{
    // C# SearchPanel_SearchChanged: the edited search replaces the current history entry.
    // Outside search mode the search tab belongs to a group node, which has no entry
    // (C# uses a ModifiedSearchHistoryItem there, which can't select a group node).
    if (!this->m_searchMode || !this->m_searchTabPage || !this->m_searchTabPage->getSearch())
        return;

    if (this->m_navigationHistory)
        this->m_navigationHistory->replaceHistoryItem(HistoryItemPtr(new SearchHistoryItem(this->m_searchTabPage->getSearch())));
    this->updateSearchTitle();
}

bool MainWindow::DoSearch(const QString& fileName)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;

    bool ok = false;
    QList<Search*> searches = SearchMarshalling::LoadSearches(QString::fromUtf8(file.readAll()), &ok);
    if (!ok || searches.isEmpty())
    {
        qDeleteAll(searches);
        return false;
    }

    this->DoSearch(searches.takeFirst());
    qDeleteAll(searches);
    return true;
}

void MainWindow::ImportSearch(QWidget* parent, const QString& fileName)
{
    QString path = fileName;
    if (path.isEmpty())
    {
        path = QFileDialog::getOpenFileName(parent ? parent : this, tr("Import Search"), QString(),
                                            tr("Saved Searches (*.xensearch)"));
        if (path.isEmpty())
            return;
    }

    qInfo() << "Importing search from" << path;
    if (path.endsWith(".xensearch", Qt::CaseInsensitive) && this->DoSearch(path))
        return;

    qWarning() << "Failed to import search from" << path;
    QMessageBox::critical(parent ? parent : this, tr("Import Search"),
                          tr("%1 was unable to import a saved search from file '%2'.\n\n"
                             "Verify that the file is a valid %3 export.")
                              .arg(QCoreApplication::applicationName(), path, QStringLiteral("xensearch")));
}

void MainWindow::SearchForTag(const QString& tag)
{
    this->DoSearch(Search::SearchForTag(tag));
}

void MainWindow::SearchForFolder(const QString& path)
{
    this->DoSearch(Search::SearchForFolder(path));
}

void MainWindow::showSearchPage(XenConnection *connection, GroupingTag* groupingTag)
{
    if (!groupingTag || !this->m_searchTabPage)
        return;

    // C# parity:
    // - vApps root/group uses SearchForVappGroup
    // - folders root/group uses SearchForFolderGroup
    // - all others use SearchForNonVappGroup
    Search* search = nullptr;
    if (dynamic_cast<VAppGrouping*>(groupingTag->getGrouping()))
        search = Search::SearchForVappGroup(groupingTag->getGrouping(), groupingTag->getParent(), groupingTag->getGroup());
    else if (dynamic_cast<FolderGrouping*>(groupingTag->getGrouping()))
        search = Search::SearchForFolderGroup(groupingTag->getGrouping(), groupingTag->getParent(), groupingTag->getGroup());
    else
        search = Search::SearchForNonVappGroup(groupingTag->getGrouping(), groupingTag->getParent(), groupingTag->getGroup());

    this->showSearch(connection, search);

    // Update status bar
    QString groupName = groupingTag->getGrouping()->getGroupName(groupingTag->getGroup());
    this->ui->statusbar->showMessage(tr("Showing overview: %1").arg(groupName), 3000);
}

// C# Equivalent: SearchPage double-click handler navigates to object
// C# Reference: xenadmin/XenAdmin/Controls/XenSearch/QueryPanel.cs lines 653-660
void MainWindow::onSearchTabPageObjectSelected(const QString& objectType, const QString& objectRef)
{
    const XenObjectType selectedType = XenObject::TypeFromString(objectType);

    // Find the object in the tree and select it
    // This matches C# behavior where double-clicking in search results navigates to General tab
    QTreeWidget* tree = this->GetServerTreeWidget();
    if (!tree)
        return;

    // Search for the item in the tree
    QTreeWidgetItemIterator it(tree);
    while (*it)
    {
        QTreeWidgetItem* item = *it;
        QVariant data = item->data(0, Qt::UserRole);
        
        XenObjectType itemType = XenObjectType::Null;
        QString itemRef;
        QSharedPointer<XenObject> obj = data.value<QSharedPointer<XenObject>>();
        if (obj)
        {
            itemType = obj->GetObjectType();
            itemRef = obj->OpaqueRef();
        }

        if (itemType == selectedType && itemRef == objectRef)
        {
            // Found the item - select it (this will trigger onTreeItemSelected)
            tree->setCurrentItem(item);
            tree->scrollToItem(item);

            // Switch to General tab if it exists (matches C# behavior)
            // C# Reference: xenadmin/XenAdmin/Controls/XenSearch/QueryPanel.cs line 659
            for (int i = 0; i < this->ui->mainTabWidget->count(); ++i)
            {
                BaseTabPage* page = qobject_cast<BaseTabPage*>(this->ui->mainTabWidget->widget(i));
                if (page && page->GetTitle() == tr("General"))
                {
                    this->ui->mainTabWidget->setCurrentIndex(i);
                    break;
                }
            }

            break;
        }

        ++it;
    }
}

void MainWindow::hideShownPage()
{
    if (this->m_shownPage)
        this->m_shownPage->OnPageHidden();
    this->m_shownPage = nullptr;
}

void MainWindow::clearTabs()
{
    // Block signals to prevent spurious onTabChanged() calls during tab removal
    // Each removeTab() would otherwise trigger currentChanged with shifting indices
    bool oldState = this->ui->mainTabWidget->blockSignals(true);

    this->hideShownPage();

    // Remove all tabs without destroying the underlying widgets.
    // The BaseTabPage instances are owned by m_tabPages and reused, so we
    // just detach them from the QTabWidget here.
    while (this->ui->mainTabWidget->count() > 0)
    {
        QWidget* widget = this->ui->mainTabWidget->widget(0);
        this->ui->mainTabWidget->removeTab(0);
        if (widget && widget != this->m_placeholderWidget)
        {
            widget->setParent(nullptr);
        }
    }
    
    // Restore signal state
    this->ui->mainTabWidget->blockSignals(oldState);
}

// C# Equivalent: GetNewTabPages() - builds list of tabs based on object type
// C# Reference: xenadmin/XenAdmin/MainWindow.cs lines 1293-1393
QList<BaseTabPage*> MainWindow::getNewTabPages(QSharedPointer<XenObject> xen_obj) const
{
    QList<BaseTabPage*> newTabs;

    const XenObjectType objectType = xen_obj->GetObjectType();
    const bool isHost = (objectType == XenObjectType::Host);
    const bool isVM = (objectType == XenObjectType::VM);
    const bool isPool = (objectType == XenObjectType::Pool);
    const bool isSR = (objectType == XenObjectType::SR);
    const bool isNetwork = (objectType == XenObjectType::Network);
    const QSharedPointer<Host> hostObj = isHost ? qSharedPointerDynamicCast<Host>(xen_obj) : QSharedPointer<Host>();
    const bool isHostLive = hostObj && hostObj->IsLive();

    // Get tab pointers from m_tabPages
    BaseTabPage* generalTab = nullptr;
    BaseTabPage* memoryTab = nullptr;
    BaseTabPage* vmStorageTab = nullptr;
    BaseTabPage* srStorageTab = nullptr;
    BaseTabPage* physicalStorageTab = nullptr;
    BaseTabPage* networkTab = nullptr;
    BaseTabPage* nicsTab = nullptr;
    BaseTabPage* gpuTab = nullptr;
    BaseTabPage* usbTab = nullptr;
    BaseTabPage* performanceTab = nullptr;
    BaseTabPage* haTab = nullptr;
    BaseTabPage* snapshotsTab = nullptr;
    BaseTabPage* consoleTab = nullptr;
    BaseTabPage* cvmConsoleTab = nullptr;
    BaseTabPage* searchTab = nullptr;
    BaseTabPage* adTab = nullptr;

    for (BaseTabPage* tab : this->m_tabPages)
    {
        switch (tab->GetType())
        {
            case BaseTabPage::Type::General:
                generalTab = tab;
                break;
            case BaseTabPage::Type::Memory:
                memoryTab = tab;
                break;
            case BaseTabPage::Type::VmStorage:
                vmStorageTab = tab;
                break;
            case BaseTabPage::Type::SrStorage:
                srStorageTab = tab;
                break;
            case BaseTabPage::Type::PhysicalStorage:
                physicalStorageTab = tab;
                break;
            case BaseTabPage::Type::Network:
                networkTab = tab;
                break;
            case BaseTabPage::Type::Nics:
                nicsTab = tab;
                break;
            case BaseTabPage::Type::Gpu:
                gpuTab = tab;
                break;
            case BaseTabPage::Type::Usb:
                usbTab = tab;
                break;
            case BaseTabPage::Type::Performance:
                performanceTab = tab;
                break;
            case BaseTabPage::Type::Ha:
                haTab = tab;
                break;
            case BaseTabPage::Type::Snapshots:
                snapshotsTab = tab;
                break;
            case BaseTabPage::Type::Console:
                consoleTab = tab;
                break;
            case BaseTabPage::Type::CvmConsole:
                cvmConsoleTab = tab;
                break;
            case BaseTabPage::Type::Search:
                searchTab = tab;
                break;
            case BaseTabPage::Type::Ad:
                adTab = tab;
                break;
            case BaseTabPage::Type::Unknown:
            default:
                break;
        }
    }

    // Host tab order: General, Memory, Storage, Networking, NICs, GPU, USB, Console, Performance
    // Only General if the server is down, because the others need it running
    // C# Reference: xenadmin/XenAdmin/MainWindow.cs lines 1327-1379
    if (isHost)
    {
        if (generalTab)
            newTabs.append(generalTab);
        if (memoryTab && isHostLive)
            newTabs.append(memoryTab);
        if (physicalStorageTab && isHostLive)
            newTabs.append(physicalStorageTab);
        if (networkTab && isHostLive)
            newTabs.append(networkTab);
        if (nicsTab && isHostLive)
            newTabs.append(nicsTab);
        if (gpuTab && isHostLive && !GpuHelpers::FeatureForbidden(xen_obj->GetConnection(), &Host::RestrictGpu))
            newTabs.append(gpuTab);
        if (usbTab && isHostLive && !hostObj->PUSBRefs().isEmpty())
            newTabs.append(usbTab);
        if (consoleTab && isHostLive)
            newTabs.append(consoleTab);
        if (performanceTab && isHostLive)
            newTabs.append(performanceTab);
        // C# TabPageAD: pools and live standalone servers (isPoolOrLiveStandaloneHost)
        if (adTab && isHostLive && xen_obj->GetConnection() && xen_obj->GetConnection()->GetCache()
            && !xen_obj->GetConnection()->GetCache()->GetPool())
            newTabs.append(adTab);
    }
    // VM tab order: General, Memory, Storage, Networking, Snapshots, Console, Performance
    // C# Reference: TabPageBallooning is shown for VMs (MainWindow.cs line 1328)
    else if (isVM)
    {
        const QSharedPointer<VM> vmObj = qSharedPointerDynamicCast<VM>(xen_obj);
        const bool isRealVMSelected = vmObj && vmObj->IsRealVM();
        const bool isSnapshotVm = vmObj && vmObj->IsSnapshot();

        if (generalTab)
            newTabs.append(generalTab);
        if (memoryTab)
            newTabs.append(memoryTab);
        // Match C# behavior: snapshot VMs should not expose VM Storage.
        if (vmStorageTab && !isSnapshotVm)
            newTabs.append(vmStorageTab);
        if (networkTab)
            newTabs.append(networkTab);
        // Match C# MainWindow.GetNewTabPages(): these tabs are only for real VMs.
        if (snapshotsTab && isRealVMSelected)
            newTabs.append(snapshotsTab);
        if (consoleTab && isRealVMSelected)
            newTabs.append(consoleTab);
        if (performanceTab && isRealVMSelected)
            newTabs.append(performanceTab);
    }
    // Pool tab order: General, Memory, Storage, Network, Performance
    else if (isPool)
    {
        if (generalTab)
            newTabs.append(generalTab);
        if (memoryTab)
            newTabs.append(memoryTab);
        if (physicalStorageTab)
            newTabs.append(physicalStorageTab);
        if (networkTab)
            newTabs.append(networkTab);
        if (gpuTab && !GpuHelpers::FeatureForbidden(xen_obj->GetConnection(), &Host::RestrictGpu))
            newTabs.append(gpuTab);
        if (haTab)
            newTabs.append(haTab);
        if (performanceTab)
            newTabs.append(performanceTab);
        // The C# copy in xenadmin/ no longer adds the HA and AD tabs: commit f586cc26b
        // ("removed licencing ... upsell pages") deleted their lines along with the upsell
        // pages. This follows the rule from before that commit: HA for pools, AD for pools
        // and live standalone servers.
        if (adTab)
            newTabs.append(adTab);
    }
    // SR tab order: General, Storage, CVM Console (if applicable), Search
    // C# Reference: xenadmin/XenAdmin/MainWindow.cs lines 1324, 1333, 1376, 1391
    else if (isSR)
    {
        if (generalTab)
            newTabs.append(generalTab);
        if (srStorageTab)
            newTabs.append(srStorageTab);
        // CVM Console only shown if SR has driver domain
        // C# Reference: xenadmin/XenAdmin/MainWindow.cs line 1376
        if (cvmConsoleTab)
        {
            QSharedPointer<SR> srObj = qSharedPointerDynamicCast<SR>(xen_obj);
            if (srObj && srObj->HasDriverDomain())
                newTabs.append(cvmConsoleTab);
        }
        // Note: Performance tab is NOT shown for SR in C#
    }
    // Network tab order: General, Network
    else if (isNetwork)
    {
        if (generalTab)
            newTabs.append(generalTab);
        if (networkTab)
            newTabs.append(networkTab);
    }
    // Default: show applicable tabs
    else
    {
        for (BaseTabPage* tab : this->m_tabPages)
        {
            if (tab->IsApplicableForObjectType(xen_obj->GetObjectType()))
                newTabs.append(tab);
        }
    }

    // Always add Search tab last
    // C# Reference: xenadmin/XenAdmin/MainWindow.cs line 1391
    if (searchTab)
        newTabs.append(searchTab);

    return newTabs;
}

// The VM that runs the driver of a storage repository
static QSharedPointer<XenObject> driverDomain(const QSharedPointer<XenObject>& xen_obj)
{
    const QSharedPointer<SR> sr = qSharedPointerDynamicCast<SR>(xen_obj);
    QString vmRef;
    if (!sr || !sr->HasDriverDomain(&vmRef))
        return QSharedPointer<XenObject>();
    return sr->GetCache()->ResolveObject<VM>(vmRef);
}

void MainWindow::updateTabPages(QSharedPointer<XenObject> xen_obj, BaseTabPage::Type selectedTab)
{
    QString objectType = xen_obj->GetObjectTypeName();
    SettingsManager& settings = SettingsManager::instance();
    const bool rememberLastSelectedTab = settings.GetRememberLastSelectedTab();

    // Get the correct tabs in order for this object type
    // C# Reference: xenadmin/XenAdmin/MainWindow.cs line 1432 (ChangeToNewTabs)
    QList<BaseTabPage*> newTabs = this->getNewTabPages(xen_obj);

    // Get the last selected tab for this object (before adding tabs)
    // C# Reference: MainWindow.cs line 1434 - GetLastSelectedPage(SelectionManager.Selection.First)
    BaseTabPage::Type rememberedTabType = selectedTab;
    if (rememberLastSelectedTab && selectedTab == BaseTabPage::Type::Unknown)
        rememberedTabType = this->m_selectedTabs.value(xen_obj->OpaqueRef(), BaseTabPage::Type::Unknown);
    int pageToSelectIndex = -1;

    // Block signals during tab reconstruction to prevent premature onTabChanged calls
    // C# Reference: MainWindow.cs line 1438 - IgnoreTabChanges = true
    bool oldState = this->ui->mainTabWidget->blockSignals(true);

    // Add tabs in the correct order
    for (int i = 0; i < newTabs.size(); ++i)
    {
        BaseTabPage* tabPage = newTabs[i];

        // Set the object data on the tab page
        tabPage->SetObject(xen_obj);

        // Add the tab to the widget
        this->ui->mainTabWidget->addTab(tabPage, tabPage->GetTitle());

        // Check if this is the remembered tab
        // C# Reference: MainWindow.cs line 1460 - if (newTab == pageToSelect)
        if (rememberedTabType != BaseTabPage::Type::Unknown
            && tabPage->GetType() == rememberedTabType)
        {
            pageToSelectIndex = i;
        }
    }

    // If no remembered tab found or not applicable, default to first tab
    // C# Reference: MainWindow.cs line 1464 - if (pageToSelect == null) TheTabControl.SelectedTab = TheTabControl.TabPages[0]
    if (pageToSelectIndex < 0 && this->ui->mainTabWidget->count() > 0)
    {
        pageToSelectIndex = 0;
    }

    // Set the selected tab
    if (pageToSelectIndex >= 0)
    {
        this->ui->mainTabWidget->setCurrentIndex(pageToSelectIndex);
    }

    // Re-enable signals
    this->ui->mainTabWidget->blockSignals(oldState);

    // Save the final selection back to the map
    // C# Reference: MainWindow.cs line 1471 - SetLastSelectedPage(SelectionManager.Selection.First, TheTabControl.SelectedTab)
    if (rememberLastSelectedTab && this->ui->mainTabWidget->currentIndex() >= 0)
    {
        BaseTabPage* currentTab = qobject_cast<BaseTabPage*>(
            this->ui->mainTabWidget->currentWidget());
        if (currentTab)
        {
            this->m_selectedTabs[xen_obj->OpaqueRef()] = currentTab->GetType();
        }
    }

    // Trigger onPageShown for the initially visible tab
    if (this->ui->mainTabWidget->count() > 0 && this->ui->mainTabWidget->currentIndex() >= 0)
    {
        QWidget* currentWidget = this->ui->mainTabWidget->currentWidget();
        BaseTabPage* currentPage = qobject_cast<BaseTabPage*>(currentWidget);
        
        if (currentPage)
        {
            if (!this->m_currentObject.isNull() && currentPage->IsDirty())
                currentPage->SetObject(this->m_currentObject);

            // Handle console tabs specially - need to switch console to current object
            // Reference: C# TheTabControl_SelectedIndexChanged - console logic
            ConsoleTabPage* consoleTab = qobject_cast<ConsoleTabPage*>(currentPage);
            if (consoleTab && consoleTab->GetConsolePanel())
            {
                // Pause CVM console
                if (this->m_cvmConsolePanel)
                {
                    this->m_cvmConsolePanel->PauseAllDockedViews();
                }

                // Set current source based on object type. The user is still in the tree, so the console doesn't
                // take the keyboard (C# only if TheTabControl is the sender): the next keys would go to the VM.
                if (xen_obj && xen_obj->GetObjectType() == XenObjectType::VM)
                {
                    consoleTab->GetConsolePanel()->SetCurrentSource(xen_obj);
                    consoleTab->GetConsolePanel()->UnpauseActiveView(false);
                } else if (xen_obj && xen_obj->GetObjectType() == XenObjectType::Host)
                {
                    consoleTab->GetConsolePanel()->SetCurrentSourceHost(xen_obj);
                    consoleTab->GetConsolePanel()->UnpauseActiveView(false);
                }

                // Update RDP resolution
                consoleTab->GetConsolePanel()->UpdateRDPResolution();
            }
            else
            {
                // Check for CVM console tab
                CvmConsoleTabPage* cvmConsoleTab = qobject_cast<CvmConsoleTabPage*>(currentPage);
                if (cvmConsoleTab && cvmConsoleTab->consolePanel())
                {
                    // Pause regular console
                    if (this->m_consolePanel)
                    {
                        this->m_consolePanel->PauseAllDockedViews();
                    }

                    // Set current source for SR
                    if (xen_obj && xen_obj->GetObjectType() == XenObjectType::SR)
                    {
                        cvmConsoleTab->consolePanel()->SetCurrentSource(driverDomain(xen_obj));
                        cvmConsoleTab->consolePanel()->UnpauseActiveView(false);
                    }
                }
                else
                {
                    // Not a console tab - pause all consoles
                    if (this->m_consolePanel)
                    {
                        this->m_consolePanel->PauseAllDockedViews();
                    }
                    if (this->m_cvmConsolePanel)
                    {
                        this->m_cvmConsolePanel->PauseAllDockedViews();
                    }
                }
            }
            
            this->m_shownPage = currentPage;
            currentPage->OnPageShown();
        }
    }
}

void MainWindow::updatePlaceholderVisibility()
{
    // Count real tabs (excluding placeholder)
    int realTabCount = 0;
    for (int i = 0; i < this->ui->mainTabWidget->count(); ++i)
    {
        if (this->ui->mainTabWidget->widget(i) != this->m_placeholderWidget)
        {
            realTabCount++;
        }
    }

    // If we have real tabs, remove placeholder and show tab bar
    if (realTabCount > 0)
    {
        // Find and remove placeholder if it exists
        int placeholderIndex = this->ui->mainTabWidget->indexOf(this->m_placeholderWidget);
        if (placeholderIndex >= 0)
        {
            this->ui->mainTabWidget->removeTab(placeholderIndex);
        }
        this->ui->mainTabWidget->tabBar()->show();
    } else
    {
        // No real tabs - ensure placeholder is shown and tab bar is hidden
        int placeholderIndex = this->ui->mainTabWidget->indexOf(this->m_placeholderWidget);
        if (placeholderIndex < 0)
        {
            // Placeholder not present, add it
            this->ui->mainTabWidget->addTab(this->m_placeholderWidget, "");
        }
        this->ui->mainTabWidget->tabBar()->hide();
    }
}

/**
 * @brief Handle tab changes - pause/unpause console panels
 * Reference: MainWindow.cs TheTabControl_SelectedIndexChanged (lines 1642-1690)
 */
void MainWindow::onTabChanged(int index, bool focusConsole)
{
    SettingsManager& settings = SettingsManager::instance();
    const bool rememberLastSelectedTab = settings.GetRememberLastSelectedTab();

    // Notify the previous tab that it's being hidden
    this->hideShownPage();

    QString current_ref;
    XenObjectType currentType = XenObjectType::Null;

    if (!this->m_currentObject.isNull())
    {
        current_ref = this->m_currentObject->OpaqueRef();
        currentType = this->m_currentObject->GetObjectType();
    }

    // Notify the new tab that it's being shown
    if (index >= 0 && index < this->ui->mainTabWidget->count())
    {
        QWidget* currentWidget = this->ui->mainTabWidget->widget(index);
        BaseTabPage* currentPage = qobject_cast<BaseTabPage*>(currentWidget);

        if (currentPage && !this->m_currentObject.isNull() && currentPage->IsDirty())
            currentPage->SetObject(this->m_currentObject);

        // Check if this is the regular console tab (VM/Host consoles)
        // Reference: C# TheTabControl_SelectedIndexChanged lines 1652-1667
        ConsoleTabPage* consoleTab = qobject_cast<ConsoleTabPage*>(currentPage);

        if (consoleTab && consoleTab->GetConsolePanel())
        {
            // Console tab selected - handle console panel logic
            qDebug() << "MainWindow: Console tab selected";

            // Pause CVM console (other console panel)
            if (this->m_cvmConsolePanel)
            {
                this->m_cvmConsolePanel->PauseAllDockedViews();
            }

            // Set current source based on selection
            if (currentType == XenObjectType::VM)
            {
                consoleTab->GetConsolePanel()->SetCurrentSource(this->m_currentObject);
                consoleTab->GetConsolePanel()->UnpauseActiveView(focusConsole);
            } else if (currentType == XenObjectType::Host)
            {
                consoleTab->GetConsolePanel()->SetCurrentSourceHost(this->m_currentObject);
                consoleTab->GetConsolePanel()->UnpauseActiveView(focusConsole);
            }

            // Update RDP resolution
            consoleTab->GetConsolePanel()->UpdateRDPResolution();
        } else
        {
            // Check if this is the CVM console tab (SR driver domain consoles)
            // Reference: C# TheTabControl_SelectedIndexChanged lines 1669-1677
            CvmConsoleTabPage* cvmConsoleTab = qobject_cast<CvmConsoleTabPage*>(currentPage);

            if (cvmConsoleTab && cvmConsoleTab->consolePanel())
            {
                // CVM Console tab selected
                qDebug() << "MainWindow: CVM Console tab selected";

                // Pause regular console (other console panel)
                if (this->m_consolePanel)
                {
                    this->m_consolePanel->PauseAllDockedViews();
                }

                if (currentType == XenObjectType::SR)
                {
                    cvmConsoleTab->consolePanel()->SetCurrentSource(driverDomain(this->m_currentObject));
                    cvmConsoleTab->consolePanel()->UnpauseActiveView(focusConsole);
                }
            } else
            {
                // Not any console tab - pause all console panels
                // Reference: C# TheTabControl_SelectedIndexChanged lines 1681-1682
                if (this->m_consolePanel)
                {
                    this->m_consolePanel->PauseAllDockedViews();
                }
                if (this->m_cvmConsolePanel)
                {
                    this->m_cvmConsolePanel->PauseAllDockedViews();
                }
            }
        }

        if (currentPage)
        {
            this->m_shownPage = currentPage;
            currentPage->OnPageShown();
        }
    }

    // C# TheTabControl_SelectedIndexChanged
    this->addToHistory();

    // Save the selected tab for the current object (tab memory)
    // Reference: C# SetLastSelectedPage() - stores tab per object
    if (rememberLastSelectedTab && index >= 0 && !current_ref.isEmpty())
    {
        BaseTabPage* currentTab = qobject_cast<BaseTabPage*>(
            this->ui->mainTabWidget->widget(index));
        if (currentTab)
        {
            this->m_selectedTabs[current_ref] = currentTab->GetType();
        }
    }
}

void MainWindow::showTreeContextMenu(const QPoint& position)
{
    QTreeWidget* tree = this->GetServerTreeWidget();
    if (!tree)
        return;

    QTreeWidgetItem* item = tree->itemAt(position);
    if (!item)
        return;

    if (item->isSelected())
        tree->setCurrentItem(item, 0, QItemSelectionModel::NoUpdate);
    else
        tree->setCurrentItem(item, 0, QItemSelectionModel::ClearAndSelect);

    ContextMenuBuilder builder(this);
    QMenu* contextMenu = builder.BuildContextMenu(item, this);

    if (!contextMenu)
        return;

    // Show the context menu at the requested position
    contextMenu->exec(this->GetServerTreeWidget()->mapToGlobal(position));

    // Clean up the menu
    contextMenu->deleteLater();
}

// Public interface methods for Command classes
QTreeWidget* MainWindow::GetServerTreeWidget() const
{
    // Get tree widget from NavigationPane's NavigationView
    if (this->m_navigationPane)
    {
        auto* navView = this->m_navigationPane->GetNavigationView();
        if (navView)
        {
            return navView->TreeWidget();
        }
    }
    return nullptr;
}

NavigationPane::NavigationMode MainWindow::GetNavigationMode() const
{
    return this->m_navigationPane ? this->m_navigationPane->GetCurrentMode() : NavigationPane::Infrastructure;
}

void MainWindow::ShowStatusMessage(const QString& message, int timeout)
{
    if (timeout > 0)
        this->ui->statusbar->showMessage(message, timeout);
    else
        this->ui->statusbar->showMessage(message);
}

void MainWindow::RefreshServerTree()
{
    // Delegate tree building to NavigationView which respects current navigation mode
    if (this->m_navigationPane)
    {
        this->m_navigationPane->RequestRefreshTreeView();
    }
}

// Settings management
void MainWindow::saveSettings()
{
    SettingsManager& settings = SettingsManager::instance();

    // Save window geometry and state
    settings.SaveMainWindowGeometry(saveGeometry());
    settings.SaveMainWindowState(saveState());
    settings.SaveSplitterState(ui->centralSplitter->saveState());

    // Save debug console visibility
    if (this->m_debugWindow)
    {
        settings.SetDebugConsoleVisible(this->m_debugWindow->isVisible());
    }

    // Save expanded tree items
    QStringList expandedItems;
    QTreeWidgetItemIterator it(this->GetServerTreeWidget());
    while (*it)
    {
        if ((*it)->isExpanded())
        {
            QSharedPointer<XenObject> obj = (*it)->data(0, Qt::UserRole).value<QSharedPointer<XenObject>>();
            QString ref = obj ? obj->OpaqueRef() : QString();
            if (!ref.isEmpty())
            {
                expandedItems.append(ref);
            }
        }
        ++it;
    }
    settings.SetExpandedTreeItems(expandedItems);

    settings.Sync();
    qDebug() << "Settings saved to:" << settings.GetFileName();
}

bool MainWindow::IsConnected()
{
    Xen::ConnectionsManager *manager = Xen::ConnectionsManager::instance();
    return manager && !manager->GetConnectedConnections().isEmpty();
}

void MainWindow::ViewLogFiles(QWidget* parent)
{
    // C# Program.ViewLogFiles: open the folder of the log file, or say that there is none
    FileLogger* logger = FileLogger::instance();
    logger->Flush();

    bool exists = false;
    for (const QString& path : logger->GetLogFilePaths())
        exists = exists || (!path.isEmpty() && QFileInfo::exists(path));

    if (!exists)
    {
        QString message = tr("Log file is missing.");
        if (!logger->IsEnabled())
            message += QStringLiteral("\n\n") + tr("Writing the application log is turned off. It can be turned on in Tools > Options > Logging.");
        QMessageBox::warning(parent, QCoreApplication::applicationName(), message);
        return;
    }

    QDesktopServices::openUrl(QUrl::fromLocalFile(logger->GetDirectory()));
}

void MainWindow::loadSettings()
{
    SettingsManager& settings = SettingsManager::instance();
    if (OperationManager::instance()->GetMeddlingActionManager())
        OperationManager::instance()->GetMeddlingActionManager()->SetShowAllServerEvents(settings.GetShowAllServerEvents());

    // Restore window geometry and state
    QByteArray geometry = settings.LoadMainWindowGeometry();
    if (!geometry.isEmpty())
    {
        restoreGeometry(geometry);
    }

    QByteArray state = settings.LoadMainWindowState();
    if (!state.isEmpty())
    {
        restoreState(state);
    }

    QByteArray splitterState = settings.LoadSplitterState();
    if (!splitterState.isEmpty())
    {
        this->ui->centralSplitter->restoreState(splitterState);
    }

    // Restore debug console visibility
    if (settings.GetDebugConsoleVisible() && this->m_debugWindow)
    {
        this->m_debugWindow->show();
    }

    this->applyViewSettingsToMenu();
    this->applyDebugMenuVisibility();
    if (this->m_navigationPane)
    {
        this->updateViewMenu(this->m_navigationPane->GetCurrentMode());
    }

    qDebug() << "Settings loaded from:" << settings.GetFileName();
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    // C# MainWindow.OnClosing: ask before exiting while any task is unfinished. Tasks on the
    // server carry on without us, but work done by the client (imports, exports and the later
    // steps of multi-step actions) stops.
    bool currentTasks = false;
    for (OperationManager::OperationRecord* record : OperationManager::instance()->GetRecords())
    {
        AsyncOperation* operation = record ? record->operation.data() : nullptr;
        if (operation && operation->IsRunning() && !qobject_cast<MeddlingAction*>(operation))
        {
            currentTasks = true;
            break;
        }
    }

    if (currentTasks)
    {
        CloseXenCenterWarningDialog dlg(false, nullptr, this);
        if (dlg.exec() != QDialog::Accepted)
        {
            event->ignore();
            return;
        }
    }

    // Save settings before closing
    this->saveSettings();

    // Save current connections
    this->SaveServerList();

    // Clean up operation UUIDs before exit (matches C# MainWindow.OnClosing)
    OperationManager::instance()->PrepareAllOperationsForRestart();

    // Cancel what can't continue without the client, so that it cleans up after itself (C#
    // MainWindow.OnClosing). The application waits for the action threads before it exits.
    const QList<OperationManager::OperationRecord*> unfinished = OperationManager::instance()->GetRecords();
    for (OperationManager::OperationRecord* record : unfinished)
    {
        AsyncOperation* operation = record ? record->operation.data() : nullptr;
        if (operation && operation->IsRunning() && operation->CanCancel() && !operation->IsSafeToExit())
            operation->Cancel();
    }

    // Disconnect active connections (new flow via ConnectionsManager)
    Xen::ConnectionsManager* connMgr = Xen::ConnectionsManager::instance();
    if (connMgr)
    {
        const QList<XenConnection*> connections = connMgr->GetAllConnections();
        for (XenConnection* connection : connections)
        {
            if (connection && (connection->IsConnected() || connection->InProgress()))
                connection->EndConnect();
        }
    }

    event->accept();
}

// Search functionality
void MainWindow::onSearchTextChanged(const QString& text)
{
    QTreeWidget* treeWidget = this->GetServerTreeWidget();
    if (!treeWidget)
        return;

    // If search is empty, show all items
    if (text.isEmpty())
    {
        for (int i = 0; i < treeWidget->topLevelItemCount(); ++i)
        {
            QTreeWidgetItem* item = treeWidget->topLevelItem(i);
            this->filterTreeItems(item, "");
        }
        return;
    }

    // Filter tree items based on search text
    for (int i = 0; i < treeWidget->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem* item = treeWidget->topLevelItem(i);
        this->filterTreeItems(item, text);
    }
}
void MainWindow::resetConsoles()
{
    // C# MainWindow.Default_SettingChanging
    if (!this->m_consolePanel)
        return;

    this->m_consolePanel->ResetAllViews();

    QSharedPointer<XenObject> selected = this->m_currentObject;
    if (selected && selected->GetObjectType() == XenObjectType::VM)
    {
        QSharedPointer<VM> vm = qSharedPointerDynamicCast<VM>(selected);
        if (vm && vm->IsRealVM())
            this->m_consolePanel->SetCurrentSource(selected);
    } else if (selected && selected->GetObjectType() == XenObjectType::Host)
    {
        this->m_consolePanel->SetCurrentSourceHost(selected);
    }

    this->m_consolePanel->UnpauseActiveView(false);
}

void MainWindow::focusSearch()
{
    // Ctrl+F (not in C#): the navigation pane's search box
    if (this->m_navigationPane)
        this->m_navigationPane->FocusSearchBox();
}

// NavigationPane event handlers (matches C# MainWindow.navigationPane_* methods)

void MainWindow::onNavigationModeChanged(int mode)
{
    // C# Reference: MainWindow.navigationPane_NavigationModeChanged line 2570
    // Handle navigation mode changes (Infrastructure/Objects/Organization/Searches/Notifications)
    NavigationPane::NavigationMode navMode = static_cast<NavigationPane::NavigationMode>(mode);

    if (navMode == NavigationPane::Notifications)
    {
        // Hide main tabs when in notifications mode
        // C# Reference: line 2572
        this->ui->mainTabWidget->setVisible(false);
        
        // Auto-select Alerts sub-mode when entering Notifications mode
        // This ensures something is displayed instead of showing empty area
        this->m_navigationPane->SwitchToNotificationsView(NavigationPane::Alerts);
        
        // Notification pages are shown via onNotificationsSubModeChanged
    } else
    {
        // Remember if tab control was hidden before restore
        bool tabControlWasVisible = this->ui->mainTabWidget->isVisible();

        // Restore main tabs
        // C# Reference: line 2577
        this->ui->mainTabWidget->setVisible(true);

        // Hide all notification pages when switching away from Notifications mode
        // C# Reference: foreach (var page in _notificationPages) line 2579
        for (NotificationsBasePage* page : this->m_notificationPages)
        {
            if (page->isVisible())
            {
                page->HidePage();
            }
        }

        // Force tab refresh when switching back from Notification view
        // Some tabs ignore updates when not visible (e.g., Snapshots, HA)
        // C# Reference: line 2585
        if (!tabControlWasVisible)
        {
            this->onTabChanged(this->ui->mainTabWidget->currentIndex(), false);
        }
    }

    // Update search for new mode (matches C# ViewSettingsChanged line 1981)
    this->m_navigationPane->UpdateSearch();

    this->setFiltersLabel();
    this->updateViewMenu(navMode);
}

void MainWindow::onViewTemplatesToggled(bool checked)
{
    SettingsManager::instance().SetDefaultTemplatesVisible(checked);
    this->onViewSettingsChanged();
}

void MainWindow::onViewCustomTemplatesToggled(bool checked)
{
    SettingsManager::instance().SetUserTemplatesVisible(checked);
    this->onViewSettingsChanged();
}

void MainWindow::onViewLocalStorageToggled(bool checked)
{
    SettingsManager::instance().SetLocalSRsVisible(checked);
    this->onViewSettingsChanged();
}

void MainWindow::onViewShowHiddenObjectsToggled(bool checked)
{
    SettingsManager::instance().SetShowHiddenObjects(checked);
    this->onViewSettingsChanged();
}

void MainWindow::onViewShowAllServerEventsToggled(bool checked)
{
    SettingsManager::instance().SetShowAllServerEvents(checked);

    OperationManager* opManager = OperationManager::instance();
    if (opManager && opManager->GetMeddlingActionManager())
        opManager->GetMeddlingActionManager()->SetShowAllServerEvents(checked);

    if (checked)
    {
        // Rehydrate to include events previously filtered out by default C#-style filtering.
        const QList<XenConnection*> connections = Xen::ConnectionsManager::instance()->GetAllConnections();
        for (XenConnection* conn : connections)
        {
            if (conn && conn->IsConnected() && opManager && opManager->GetMeddlingActionManager())
                opManager->GetMeddlingActionManager()->rehydrateTasks(conn);
        }
    }
    else
    {
        // Hide unknown meddling events immediately.
        QList<OperationManager::OperationRecord*> toRemove;
        const QList<OperationManager::OperationRecord*>& records = opManager->GetRecords();
        for (OperationManager::OperationRecord* record : records)
        {
            if (!record)
                continue;

            AsyncOperation* op = record->operation.data();
            MeddlingAction* meddling = qobject_cast<MeddlingAction*>(op);
            if (meddling && !meddling->IsRecognizedOperation())
                toRemove.append(record);
        }

        if (!toRemove.isEmpty())
            opManager->RemoveRecords(toRemove);
    }

    this->onViewSettingsChanged();
}

void MainWindow::onViewSettingsChanged()
{
    this->m_navigationPane->UpdateSearch();
}

void MainWindow::applyViewSettingsToMenu()
{
    SettingsManager& settings = SettingsManager::instance();
    this->ui->viewTemplatesAction->setChecked(settings.GetDefaultTemplatesVisible());
    this->ui->viewCustomTemplatesAction->setChecked(settings.GetUserTemplatesVisible());
    this->ui->viewLocalStorageAction->setChecked(settings.GetLocalSRsVisible());
    this->ui->viewShowHiddenObjectsAction->setChecked(settings.GetShowHiddenObjects());
    this->ui->viewShowAllServerEventsAction->setChecked(settings.GetShowAllServerEvents());
}

void MainWindow::applyDebugMenuVisibility()
{
    SettingsManager& settings = SettingsManager::instance();
    if (this->ui->menuDebug)
        this->ui->menuDebug->menuAction()->setVisible(settings.GetShowDebugMenu());
}

void MainWindow::updateViewMenu(NavigationPane::NavigationMode mode)
{
    const bool isInfrastructure = mode == NavigationPane::Infrastructure;
    const bool isNotifications = mode == NavigationPane::Notifications;

    this->ui->viewTemplatesAction->setVisible(isInfrastructure);
    this->ui->viewCustomTemplatesAction->setVisible(isInfrastructure);
    this->ui->viewLocalStorageAction->setVisible(isInfrastructure);
    this->ui->viewMenuSeparator1->setVisible(isInfrastructure);

    const bool showHiddenVisible = !isNotifications;
    const bool showAllServerEventsVisible = isNotifications;
    this->ui->viewShowHiddenObjectsAction->setVisible(showHiddenVisible);
    this->ui->viewShowAllServerEventsAction->setVisible(showAllServerEventsVisible);
    this->ui->viewMenuSeparator2->setVisible(showHiddenVisible || showAllServerEventsVisible);
}

void MainWindow::refreshNotificationsTitle(NavigationPane::NotificationsSubMode mode, bool force)
{
    if (!this->m_titleBar || !this->m_navigationPane)
        return;

    if (!force)
    {
        // Only while that sub-mode's page is shown (C#: if (alertPage.Visible) ...)
        bool shown = false;
        for (NotificationsBasePage* page : this->m_notificationPages)
        {
            if (page->GetNotificationsSubMode() == mode && page->isVisible())
            {
                shown = true;
                break;
            }
        }
        if (!shown)
            return;
    }

    this->m_titleBar->SetTitle(this->m_navigationPane->GetNotificationsSubModeText(mode));
    this->m_titleBar->SetIcon(this->m_navigationPane->GetNotificationsSubModeIcon(mode));
}

void MainWindow::setFiltersLabel()
{
    if (!this->m_titleBar)
        return;

    bool pageShown = false;
    bool filterIsOn = false;
    for (NotificationsBasePage* page : this->m_notificationPages)
    {
        if (!page->isVisible())
            continue;
        pageShown = true;
        if (page->GetFilterIsOn())
            filterIsOn = true;
    }

    this->m_titleBar->SetFiltersText(pageShown
        ? (filterIsOn ? tr("Filters are ON") : tr("Filters are OFF"))
        : QString());
}

void MainWindow::updateAlertsCount()
{
    // C# Reference: MainWindow.XenCenterAlerts_CollectionChanged
    const int count = XenLib::AlertManager::instance()->NonDismissingAlertCount();
    this->m_navigationPane->UpdateNotificationsButton(NavigationPane::Alerts, count);

    this->m_statusButtonAlerts->setText(QString::number(count));
    this->m_statusButtonAlerts->setVisible(count > 0);
    this->refreshNotificationsTitle(NavigationPane::Alerts);
}

void MainWindow::updateEventsErrorCount()
{
    // C# Reference: MainWindow.UpdateErrorStatusButton
    // errors: completed, unsuccessful, not cancelled; progress: not completed yet
    int errorCount = 0;
    int progressCount = 0;
    for (const OperationManager::OperationRecord* record : OperationManager::instance()->GetRecords())
    {
        if (!record)
            continue;
        if (record->state == AsyncOperation::Failed)
            ++errorCount;
        else if (record->state == AsyncOperation::NotStarted || record->state == AsyncOperation::Running)
            ++progressCount;
    }
    this->m_navigationPane->UpdateNotificationsButton(NavigationPane::Events, errorCount);

    this->m_statusButtonErrors->setText(QString::number(errorCount));
    this->m_statusButtonErrors->setVisible(errorCount > 0);

    this->m_statusButtonProgress->setText(QString::number(progressCount));
    this->m_statusButtonProgress->setVisible(progressCount > 0);
    if (this->m_statusProgressMovie->isValid())
    {
        // Only animate while the button is shown
        if (progressCount > 0 && this->m_statusProgressMovie->state() != QMovie::Running)
            this->m_statusProgressMovie->start();
        else if (progressCount == 0 && this->m_statusProgressMovie->state() == QMovie::Running)
            this->m_statusProgressMovie->stop();
    }
    this->refreshNotificationsTitle(NavigationPane::Events);
}

void MainWindow::onNotificationsSubModeChanged(int subMode)
{
    // C# Reference: MainWindow.navigationPane_NotificationsSubModeChanged line 2551
    // Show the correct notification page based on sub-mode selection
    
    NavigationPane::NotificationsSubMode mode = static_cast<NavigationPane::NotificationsSubMode>(subMode);
    
    // Show the page matching this sub-mode, hide all others
    // C# Reference: foreach (var page in _notificationPages)
    for (NotificationsBasePage* page : this->m_notificationPages)
    {
        if (page->GetNotificationsSubMode() == mode)
        {
            page->ShowPage(); // C# ShowPage()
        }
        else if (page->isVisible())
        {
            page->HidePage(); // C# HidePage()
        }
    }

    // Hide tab control when showing notification pages
    // C# Reference: line 2565
    this->ui->mainTabWidget->setVisible(false);

    // Update title label and icon for notification pages
    // C# Reference: TitleLabel.Text = submodeItem.Text; TitleIcon.Image = submodeItem.Image;
    this->refreshNotificationsTitle(mode, true);

    this->setFiltersLabel();
    
    qDebug() << "Switched to notifications sub-mode:" << subMode;
}

void MainWindow::onNavigationPaneTreeViewSelectionChanged()
{
    // Ignore tree view selection changes when in Notifications mode
    // The title should show the notification sub-mode (Alerts/Events), not tree selection
    if (this->m_navigationPane && this->m_navigationPane->GetCurrentMode() == NavigationPane::Notifications)
        return;
    
    // Forward to existing tree selection handler
    this->onTreeItemSelected();
}

void MainWindow::onNavigationPaneTreeNodeRightClicked()
{
    // Matches C# MainWindow.navigationPane_TreeNodeRightClicked
    // Context menu is already handled via customContextMenuRequested signal
}

void MainWindow::onNavigationPaneTreeNodeActivated(QSharedPointer<XenObject> object)
{
    if (!object)
        return;

    // Match C# NavigationView.treeView_NodeMouseDoubleClick: reconnect first,
    // otherwise dispatch the normal command for this node's current state.
    XenConnection* connection = object->GetConnection();
    if (connection && !connection->IsConnected())
    {
        ReconnectHostCommand command(QList<XenConnection*>{connection}, this);
        if (command.CanRun())
            command.Run();
        return;
    }

    auto run = [object](Command& command)
    {
        command.SetSelectionOverride(QList<QSharedPointer<XenObject>>{object});
        if (command.CanRun())
            command.Run();
    };

    const auto vm = qSharedPointerDynamicCast<VM>(object);
    if (vm)
    {
        if (vm->IsTemplate())
        {
            NewVMCommand command(vm->GetUUID(), this);
            run(command);
        } else if (vm->GetPowerState() == "Halted" && vm->GetAllowedOperations().contains("start"))
        {
            StartVMCommand command(this);
            run(command);
        } else if (vm->GetPowerState() == "Suspended" && vm->GetAllowedOperations().contains("resume"))
        {
            ResumeVMCommand command(this);
            run(command);
        }
        return;
    }

    if (object->GetObjectType() == XenObjectType::Host)
    {
        PowerOnHostCommand command(this);
        run(command);
    }
}

void MainWindow::onNavigationPaneDragDropCommandActivated(const QString& commandKey)
{
    if (commandKey.startsWith(QStringLiteral("folder:")))
    {
        const QString targetPath = commandKey.mid(QStringLiteral("folder:").size()).trimmed();
        if (targetPath.isEmpty())
            return;

        DragDropIntoFolderCommand cmd(this, targetPath, this);
        if (cmd.CanRun())
            cmd.Run();
        return;
    }

    if (commandKey.startsWith(QStringLiteral("tag:")))
    {
        const QString tag = commandKey.mid(QStringLiteral("tag:").size()).trimmed();
        if (tag.isEmpty())
            return;

        DragDropTagCommand cmd(this, tag, this);
        if (cmd.CanRun())
            cmd.Run();
    }
}

void MainWindow::filterTreeItems(QTreeWidgetItem* item, const QString& searchText)
{
    if (!item)
        return;

    // Check if this item or any of its children match
    bool itemMatches = searchText.isEmpty() || this->itemMatchesSearch(item, searchText);
    bool hasVisibleChild = false;

    // Recursively filter children
    for (int i = 0; i < item->childCount(); ++i)
    {
        QTreeWidgetItem* child = item->child(i);
        this->filterTreeItems(child, searchText);
        if (!child->isHidden())
        {
            hasVisibleChild = true;
        }
    }

    // Show item if it matches or has visible children
    item->setHidden(!itemMatches && !hasVisibleChild);

    // Expand items that have visible children when searching
    if (!searchText.isEmpty() && hasVisibleChild)
    {
        item->setExpanded(true);
    }
}

bool MainWindow::itemMatchesSearch(QTreeWidgetItem* item, const QString& searchText)
{
    if (!item || searchText.isEmpty())
        return true;

    // Case-insensitive search in item text
    QString itemText = item->text(0).toLower();
    QString search = searchText.toLower();

    if (itemText.contains(search))
        return true;

    // Also search in item data (uuid, type, etc.)
    QVariant data = item->data(0, Qt::UserRole);
    if (data.canConvert<QSharedPointer<XenObject>>())
    {
        QSharedPointer<XenObject> obj = data.value<QSharedPointer<XenObject>>();
        if (obj)
        {
            QString objectType = obj->GetObjectTypeName().toLower();
            QString uuid = obj->GetUUID().toLower();
            if (objectType.contains(search) || uuid.contains(search))
                return true;
        }
    }

    return false;
}

void MainWindow::restoreConnections()
{
    qDebug() << "XenAdmin Qt: Restoring saved connections...";

    // Always restore profiles into the ConnectionsManager; only auto-connect if enabled.
    bool saveSession = SettingsManager::instance().GetSaveSession();
    bool savePasswords = SettingsManager::instance().GetSavePasswords();
    bool autoReconnect = SettingsManager::instance().GetAutoReconnect();

    if (!saveSession)
    {
        qDebug() << "XenAdmin Qt: Session saving is disabled; skipping restore";
        return;
    }

    if (SettingsManager::instance().ArePasswordsLocked())
    {
        QByteArray storedHash = SettingsManager::instance().GetMainPasswordHash();
        QByteArray hashSalt = SettingsManager::instance().GetMainPasswordHashSalt();
        QByteArray keySalt = SettingsManager::instance().GetMainKeySalt();
        int iterations = SettingsManager::instance().GetMainKdfIterations();
        if (storedHash.isEmpty() || hashSalt.isEmpty() || keySalt.isEmpty() || iterations <= 0)
        {
            qWarning() << "XenAdmin Qt: Main password required but its hash or salts are missing; restoring without passwords";
        } else
        {
            EnterMainPasswordDialog enterPassword(storedHash, hashSalt, keySalt, iterations, this);
            if (enterPassword.exec() == QDialog::Accepted)
                SettingsManager::instance().SetMainKey(enterPassword.GetDerivedKey());
            else
                qDebug() << "XenAdmin Qt: Main password entry canceled; restoring without passwords";
        }
    }

    // Without the main password the servers are still listed, but disconnected (as in C#)
    const bool locked = SettingsManager::instance().ArePasswordsLocked();

    // Load all saved connection profiles
    QList<ConnectionProfile> profiles = SettingsManager::instance().LoadConnectionProfiles();

    if (profiles.isEmpty())
    {
        qDebug() << "XenAdmin Qt: No saved connection profiles found";
        return;
    }

    qDebug() << "XenAdmin Qt: Found" << profiles.size() << "saved connection profile(s)";

    Xen::ConnectionsManager* connMgr = Xen::ConnectionsManager::instance();
    if (!connMgr)
    {
        qWarning() << "XenAdmin Qt: ConnectionsManager not available, skipping restore";
        return;
    }

    // Restore connections that have autoConnect enabled or were previously connected
    for (const ConnectionProfile& profile : profiles)
    {
        ConnectionProfile effectiveProfile = profile;
        if (!savePasswords)
        {
            effectiveProfile.SetRememberPassword(false);
            effectiveProfile.SetPassword(QString());
        }

        // Only auto-connect when allowed and passwords are saved
        bool shouldConnect = autoReconnect && savePasswords && !locked && (effectiveProfile.GetAutoConnect() || !effectiveProfile.SaveDisconnected());

        if (shouldConnect)
        {
            qDebug() << "XenAdmin Qt: Restoring connection to" << effectiveProfile.DisplayName();
        } else
        {
            qDebug() << "XenAdmin Qt: Adding disconnected profile" << effectiveProfile.DisplayName();
        }

        XenConnection* connection = new XenConnection(nullptr);
        connection->SetHostname(effectiveProfile.GetHostname());
        connection->SetPort(effectiveProfile.GetPort());
        connection->SetUsername(effectiveProfile.GetUsername());
        connection->SetPassword(effectiveProfile.GetPassword());
        connection->SetSaveDisconnected(effectiveProfile.SaveDisconnected());
        connection->SetPoolMembers(effectiveProfile.GetPoolMembers());
        connection->SetExpectPasswordIsCorrect(!effectiveProfile.GetPassword().isEmpty());
        connection->SetFromDialog(false);

        connMgr->AddConnection(connection);

        if (shouldConnect)
            XenConnectionUI::BeginConnect(connection, true, this, true);
    }
}

void MainWindow::LoadUnlockedPasswords()
{
    const QList<ConnectionProfile> profiles = SettingsManager::instance().LoadConnectionProfiles();
    for (XenConnection* connection : Xen::ConnectionsManager::instance()->GetAllConnections())
    {
        for (const ConnectionProfile& profile : profiles)
        {
            if (profile.GetPassword().isEmpty() || !connection->GetPassword().isEmpty() ||
                profile.GetHostname() != connection->GetHostname() || profile.GetPort() != connection->GetPort())
                continue;
            connection->SetPassword(profile.GetPassword());
            connection->SetExpectPasswordIsCorrect(true);
        }
    }
}

void MainWindow::SaveServerList()
{
    qDebug() << "XenAdmin Qt: Saving server list...";

    bool reqpass = SettingsManager::instance().GetRequirePass();
    if (!reqpass)
    {
        qDebug() << "reqpass false";
    }

    Xen::ConnectionsManager* connMgr = Xen::ConnectionsManager::instance();
    if (!connMgr)
    {
        qWarning() << "XenAdmin Qt: ConnectionsManager not available, skipping save";
        return;
    }

    const bool saveSession = SettingsManager::instance().GetSaveSession();
    const bool savePasswords = SettingsManager::instance().GetSavePasswords();

    if (!saveSession)
    {
        QList<ConnectionProfile> profiles = SettingsManager::instance().LoadConnectionProfiles();
        for (const ConnectionProfile& profile : profiles)
        {
            SettingsManager::instance().RemoveConnectionProfile(profile.GetName());
        }
        SettingsManager::instance().Sync();
        qDebug() << "XenAdmin Qt: Session saving disabled; cleared stored profiles";
        return;
    }

    const QList<XenConnection*> connections = connMgr->GetAllConnections();
    const auto nameFor = [](const QString& hostname, int port)
    {
        return port == 443 ? hostname : QString("%1:%2").arg(hostname).arg(port);
    };
    QSet<QString> names;
    for (const XenConnection* connection : connections)
    {
        if (connection)
            names.insert(nameFor(connection->GetHostname(), connection->GetPort()));
    }

    // Profiles that stay are not removed first: a locked password can't be written again
    const bool locked = SettingsManager::instance().ArePasswordsLocked();
    QList<ConnectionProfile> profiles = SettingsManager::instance().LoadConnectionProfiles();
    QMap<QString, ConnectionProfile> existing;
    for (const ConnectionProfile& profile : profiles)
    {
        const QString key = profile.GetHostname() + ":" + QString::number(profile.GetPort());
        existing.insert(key, profile);
        if (!profile.GetName().isEmpty() && !names.contains(profile.GetName()))
            SettingsManager::instance().RemoveConnectionProfile(profile.GetName());
    }

    for (XenConnection* connection : connections)
    {
        if (!connection)
            continue;

        const QString hostname = connection->GetHostname();
        const int port = connection->GetPort();
        const QString key = hostname + ":" + QString::number(port);
        const QString profileName = nameFor(hostname, port);

        ConnectionProfile profile = existing.value(key, ConnectionProfile(profileName, hostname, port,
                                                                          connection->GetUsername(), false));

        profile.SetName(profileName);
        profile.SetHostname(hostname);
        profile.SetPort(port);
        profile.SetUsername(connection->GetUsername());
        // Nothing was connected automatically while locked, but it should be again next time
        if (!locked || connection->IsConnected() || !existing.contains(key))
            profile.SetSaveDisconnected(!connection->IsConnected());
        profile.SetPoolMembers(connection->GetPoolMembers());

        const bool rememberPassword = savePasswords && !connection->GetPassword().isEmpty();
        profile.SetRememberPassword(rememberPassword);
        if (rememberPassword)
            profile.SetPassword(connection->GetPassword());
        else
            profile.SetPassword(QString());

        QString friendlyName = profile.GetFriendlyName();
        XenCache* cache = connection->GetCache();
        if (cache)
        {
            const QList<QVariantMap> pools = cache->GetAllData("pool");
            if (!pools.isEmpty())
            {
                friendlyName = pools.first().value("name_label").toString();
                if (friendlyName.isEmpty())
                    friendlyName = pools.first().value("name").toString();
            }
        }

        if (!friendlyName.isEmpty())
            profile.SetFriendlyName(friendlyName);

        SettingsManager::instance().SaveConnectionProfile(profile);
    }

    qDebug() << "XenAdmin Qt: Saved" << connections.size() << "connection profile(s)";
    SettingsManager::instance().Sync();
}

void MainWindow::updateConnectionProfileFromCache(XenConnection* connection, XenCache* cache)
{
    if (!connection || !cache)
        return;

    if (!SettingsManager::instance().GetSaveSession())
        return;

    const QString hostname = connection->GetHostname();
    const int port = connection->GetPort();
    const QString profileName = port == 443
        ? hostname
        : QString("%1:%2").arg(hostname).arg(port);

    QList<ConnectionProfile> profiles = SettingsManager::instance().LoadConnectionProfiles();
    ConnectionProfile targetProfile;
    bool found = false;

    for (const ConnectionProfile& profile : profiles)
    {
        if (profile.GetHostname() == hostname && profile.GetPort() == port)
        {
            targetProfile = profile;
            found = true;
            break;
        }
    }

    if (!found)
    {
        targetProfile = ConnectionProfile(profileName, hostname, port, connection->GetUsername(), !connection->GetPassword().isEmpty());
    }

    targetProfile.SetName(profileName);
    targetProfile.SetHostname(hostname);
    targetProfile.SetPort(port);
    targetProfile.SetUsername(connection->GetUsername());
    targetProfile.SetSaveDisconnected(false);

    const bool savePasswords = SettingsManager::instance().GetSavePasswords();
    const bool rememberPassword = savePasswords && !connection->GetPassword().isEmpty();
    targetProfile.SetRememberPassword(rememberPassword);
    if (rememberPassword)
        targetProfile.SetPassword(connection->GetPassword());
    else
        targetProfile.SetPassword(QString());

    QString poolName;
    const QList<QVariantMap> pools = cache->GetAllData("pool");
    if (!pools.isEmpty())
    {
        poolName = pools.first().value("name_label").toString();
        if (poolName.isEmpty())
            poolName = pools.first().value("name").toString();
    }

    if (!poolName.isEmpty())
        targetProfile.SetFriendlyName(poolName);

    SettingsManager::instance().SaveConnectionProfile(targetProfile);
    SettingsManager::instance().UpdateServerHistory(profileName);
    SettingsManager::instance().Sync();
}

void MainWindow::onCacheObjectChanged(QSharedPointer<XenObject> object)
{
    if (!object)
        return;

    XenConnection* connection = object->GetConnection();
    if (!connection)
        return;

    const XenObjectType changedType = object->GetObjectType();
    const QString objectRef = object->OpaqueRef();

    if (changedType == XenObjectType::Host && connection->IsConnected())
        this->checkMaintenanceMode(object.staticCast<Host>());

    // If the changed object is the currently displayed one, refresh the tabs
    if (!this->m_currentObject.isNull()
        && connection == this->m_currentObject->GetConnection()
        && changedType == this->m_currentObject->GetObjectType()
        && objectRef == this->m_currentObject->OpaqueRef())
    {
        BaseTabPage* currentTab = qobject_cast<BaseTabPage*>(this->ui->mainTabWidget->currentWidget());

        // Mark all tabs dirty, but immediately refresh only the visible tab.
        for (int i = 0; i < this->ui->mainTabWidget->count(); ++i)
        {
            BaseTabPage* tabPage = qobject_cast<BaseTabPage*>(this->ui->mainTabWidget->widget(i));
            if (!tabPage)
                continue;

            // It shows a search, which may be edited or another one. SetObject() would replace it.
            if (tabPage == this->m_searchTabPage)
            {
                if (tabPage == currentTab)
                    this->m_searchTabPage->buildList();
                continue;
            }

            tabPage->MarkDirty();
            if (tabPage == currentTab)
                tabPage->SetObject(this->m_currentObject);
        }
        this->updateToolbarsAndMenus();
    }
}

void MainWindow::onCacheObjectRemoved(QSharedPointer<XenObject> object)
{
    if (!object)
        return;

    if (object->GetObjectType() == XenObjectType::VM)
        this->closeConsoleViewsForVmRef(object->OpaqueRef());

    // The placeholder of a server that has just connected is removed while the tree is being built
    if (!object->OpaqueRef().startsWith("OpaqueRef:"))
        return;

    // As in C#, a deleted object leaves the selection, and the title, tabs and buttons follow that
    const auto isRemoved = [&object](const QSharedPointer<XenObject>& other)
    {
        return other && other->GetObjectType() == object->GetObjectType() && other->OpaqueRef() == object->OpaqueRef()
               && other->GetConnection() == object->GetConnection();
    };
    QTreeWidget* tree = this->GetServerTreeWidget();
    QList<QTreeWidgetItem*> removed, left;
    for (QTreeWidgetItem* item : tree->selectedItems())
        (isRemoved(item->data(0, Qt::UserRole).value<QSharedPointer<XenObject>>()) ? removed : left).append(item);
    const bool wasShown = isRemoved(this->m_currentObject); // The tree may be filtered
    if (removed.isEmpty() && !wasShown)
        return;

    {
        const QSignalBlocker blocker(tree);
        tree->setCurrentItem(left.value(0), 0, QItemSelectionModel::NoUpdate);
        for (QTreeWidgetItem* item : removed)
            item->setSelected(false);
    }
    if (wasShown)
    {
        this->m_currentObject.clear();
        this->m_lastSelectedRef.clear();
    }
    if (this->m_searchMode)
        this->updateToolbarsAndMenus(); // The search stays
    else
        this->onNavigationPaneTreeViewSelectionChanged();
}

void MainWindow::onMessageReceived(const QString& messageRef, const QVariantMap& messageData)
{
    (void) messageRef;
    XenConnection* connection = qobject_cast<XenConnection*>(sender());
    if (!connection)
        return;

    XenLib::MessageAlert::AddMessages(connection, {messageData});
}

void MainWindow::onMessageRemoved(const QString& messageRef)
{
    // C# Reference: MainWindow.cs line 1013 - MessageAlert.RemoveAlert(m)
    // Remove alert when XenAPI message is deleted
    
    XenLib::MessageAlert::RemoveAlert(messageRef);
}

// Operation progress tracking (matches C# History_CollectionChanged pattern)
void MainWindow::onNewOperation(AsyncOperation* operation)
{
    if (!operation)
        return;

    // Set this operation as the one to track in status bar (matches C# statusBarAction = action)
    this->m_statusBarAction = operation;

    // Connect to operation's progress and completion signals (matches C# action.Changed/Completed events)
    connect(operation, &AsyncOperation::progressChanged, this, &MainWindow::onOperationProgressChanged);
    connect(operation, &AsyncOperation::completed, this, &MainWindow::onOperationCompleted);
    connect(operation, &AsyncOperation::failed, this, &MainWindow::onOperationFailed);
    connect(operation, &AsyncOperation::cancelled, this, &MainWindow::onOperationCancelled);

    // Show initial status
    this->m_statusLabel->setText(operation->GetTitle());
    this->m_statusProgressBar->setValue(0);
    this->m_statusProgressBar->setVisible(true);
}

void MainWindow::onOperationProgressChanged(int percent)
{
    AsyncOperation* operation = qobject_cast<AsyncOperation*>(sender());
    if (!operation || operation != this->m_statusBarAction)
        return; // Not the operation we're tracking

    // Update progress bar (matches C# UpdateStatusProgressBar)
    if (percent < 0)
        percent = 0;
    else if (percent > 100)
        percent = 100;

    this->m_statusProgressBar->setValue(percent);
    this->m_statusLabel->setText(operation->GetTitle());
}

void MainWindow::onOperationCompleted()
{
    AsyncOperation* operation = qobject_cast<AsyncOperation*>(sender());
    this->finalizeOperation(operation, AsyncOperation::Completed);
}

void MainWindow::onOperationFailed(const QString& error)
{
    Q_UNUSED(error);
    AsyncOperation* operation = qobject_cast<AsyncOperation*>(sender());
    this->finalizeOperation(operation, AsyncOperation::Failed);
}

void MainWindow::onOperationCancelled()
{
    AsyncOperation* operation = qobject_cast<AsyncOperation*>(sender());
    this->finalizeOperation(operation, AsyncOperation::Cancelled);
}

void MainWindow::finalizeOperation(AsyncOperation* operation, AsyncOperation::OperationState state, const QString& errorMessage)
{
    if (!operation)
        return;

    // Disconnect signals
    disconnect(operation, &AsyncOperation::progressChanged, this, &MainWindow::onOperationProgressChanged);
    disconnect(operation, &AsyncOperation::completed, this, &MainWindow::onOperationCompleted);
    disconnect(operation, &AsyncOperation::failed, this, &MainWindow::onOperationFailed);
    disconnect(operation, &AsyncOperation::cancelled, this, &MainWindow::onOperationCancelled);

    // Only update status bar if this is the tracked action
    if (this->m_statusBarAction == operation)
    {
        this->m_statusProgressBar->setVisible(false);

        QString title = operation->GetTitle();
        switch (state)
        {
            case AsyncOperation::Completed:
                this->m_statusLabel->setText(QString("%1 completed successfully").arg(title));
                this->ui->statusbar->showMessage(QString("%1 completed successfully").arg(title), 5000);
                break;
            case AsyncOperation::Failed:
            {
                QString errorText = !errorMessage.isEmpty() ? errorMessage : operation->GetErrorMessage();
                if (errorText.isEmpty())
                    errorText = tr("Unknown error");
                QString shortError = operation->GetShortErrorMessage();
                QString statusErrorText = shortError.isEmpty() ? errorText : shortError;
                this->m_statusLabel->setText(QString("%1 failed").arg(title));
                this->ui->statusbar->showMessage(QString("%1 failed: %2").arg(title, statusErrorText), 10000);
                break;
            }
            case AsyncOperation::Cancelled:
                this->m_statusLabel->setText(QString("%1 cancelled").arg(title));
                this->ui->statusbar->showMessage(QString("%1 was cancelled").arg(title), 5000);
                break;
            default:
                break;
        }

        this->m_statusBarAction = nullptr;
    }

    // C# relies on event poller updates; no explicit cache refresh here.
}

void MainWindow::initializeToolbar()
{
    // Get toolbar from UI file (matches C# ToolStrip in MainWindow.Designer.cs)
    this->m_toolBar = this->ui->mainToolBar;

    QAction* firstToolbarAction = this->m_toolBar->actions().isEmpty() ? nullptr : this->m_toolBar->actions().first();

    // Add Back button with dropdown at the beginning (C# backButton - ToolStripSplitButton)
    this->m_backButton = new QToolButton(this);
    this->m_backButton->setIcon(QIcon(":/icons/back.png"));
    this->m_backButton->setText("Back");
    this->m_backButton->setToolTip("Back");
    this->m_backButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    this->m_backButton->setPopupMode(QToolButton::MenuButtonPopup); // Split button style
    QMenu* backMenu = new QMenu(this->m_backButton);
    this->m_backButton->setMenu(backMenu);
    connect(this->m_backButton, &QToolButton::clicked, this, &MainWindow::onBackButton);
    connect(backMenu, &QMenu::aboutToShow, this, [this, backMenu]() {
        if (this->m_navigationHistory)
        {
            this->m_navigationHistory->populateBackDropDown(backMenu);
        }
    });
    this->m_toolBar->insertWidget(firstToolbarAction, this->m_backButton);

    // Add Forward button with dropdown (C# forwardButton - ToolStripSplitButton)
    this->m_forwardButton = new QToolButton(this);
    this->m_forwardButton->setIcon(QIcon(":/icons/forward.png"));
    this->m_forwardButton->setText("Forward");
    this->m_forwardButton->setToolTip("Forward");
    this->m_forwardButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    this->m_forwardButton->setPopupMode(QToolButton::MenuButtonPopup); // Split button style
    QMenu* forwardMenu = new QMenu(this->m_forwardButton);
    this->m_forwardButton->setMenu(forwardMenu);
    connect(this->m_forwardButton, &QToolButton::clicked, this, &MainWindow::onForwardButton);
    connect(forwardMenu, &QMenu::aboutToShow, this, [this, forwardMenu]() {
        if (this->m_navigationHistory)
        {
            this->m_navigationHistory->populateForwardDropDown(forwardMenu);
        }
    });
    this->m_toolBar->insertWidget(firstToolbarAction, this->m_forwardButton);

    // Add separator after navigation buttons
    this->m_toolBar->insertSeparator(this->m_toolBar->actions().first());

    // Connect toolbar actions to slots (actions defined in mainwindow.ui)
    connect(ui->addServerAction, &QAction::triggered, this, &MainWindow::connectToServer);
    connect(ui->newStorageAction, &QAction::triggered, this, &MainWindow::showNewStorageRepositoryWizard);
    connect(ui->newVmAction, &QAction::triggered, this, &MainWindow::onNewVM);
    connect(ui->shutDownAction, &QAction::triggered, this, &MainWindow::onShutDownButton);
    connect(ui->powerOnHostAction, &QAction::triggered, this, &MainWindow::onPowerOnHostButton);
    connect(ui->startVMAction, &QAction::triggered, this, &MainWindow::onStartVMButton);
    connect(ui->rebootAction, &QAction::triggered, this, &MainWindow::onRebootButton);
    connect(ui->resumeAction, &QAction::triggered, this, &MainWindow::onResumeButton);
    connect(ui->suspendAction, &QAction::triggered, this, &MainWindow::onSuspendButton);
    connect(ui->pauseAction, &QAction::triggered, this, &MainWindow::onPauseButton);
    connect(ui->unpauseAction, &QAction::triggered, this, &MainWindow::onUnpauseButton);
    connect(ui->forceShutdownAction, &QAction::triggered, this, &MainWindow::onForceShutdownButton);
    connect(ui->forceRebootAction, &QAction::triggered, this, &MainWindow::onForceRebootButton);
    // Those of the VM menu are always there, while the toolbar only shows them if a clean shutdown isn't possible
    connect(ui->forceShutdownMenuAction, &QAction::triggered, this, &MainWindow::onForceShutdownButton);
    connect(ui->forceRebootMenuAction, &QAction::triggered, this, &MainWindow::onForceRebootButton);

    // TODO: Add Docker container buttons when needed

    // Initial state - disable all action buttons
    this->updateToolbarsAndMenus();
}

void MainWindow::updateToolbarsAndMenus()
{
    // Matches C# MainWindow.UpdateToolbars() which calls UpdateToolbarsCore() and MainMenuBar_MenuActivate()
    // This is the SINGLE source of truth for both toolbar AND menu item states
    // Both read from the same Command objects

    // Management buttons - driven by active connections (C# uses selection-based model)
    this->ui->addServerAction->setEnabled(true); // Always enabled
    Xen::ConnectionsManager* connMgr = Xen::ConnectionsManager::instance();
    const bool anyConnected = connMgr && !connMgr->GetConnectedConnections().isEmpty();
    this->ui->addPoolAction->setEnabled(this->m_commands["NewPool"]->CanRun());
    this->ui->newStorageAction->setEnabled(anyConnected);
    this->ui->newVmAction->setEnabled(anyConnected);

    // Get current selection (if any)
    QTreeWidgetItem* currentItem = this->GetServerTreeWidget()->currentItem();
    QString objectType;
    QString objectRef;
    XenConnection* connection = nullptr;
    XenObjectType selectedType = XenObjectType::Null;
    if (currentItem)
    {
        QVariant data = currentItem->data(0, Qt::UserRole);
        if (data.canConvert<QSharedPointer<XenObject>>())
        {
            QSharedPointer<XenObject> obj = data.value<QSharedPointer<XenObject>>();
            if (obj)
            {
                objectType = obj->GetObjectTypeName();
                objectRef = obj->OpaqueRef();
                connection = obj->GetConnection();
                selectedType = obj->GetObjectType();
            }
        }
        else if (data.canConvert<XenConnection*>())
        {
            objectType = "disconnected_host";
            objectRef = QString();
        }
    }
    const bool hasToolbarSelection = currentItem && !objectType.isEmpty() && objectType != "disconnected_host";

    // ========================================================================
    // COMMAND STATES - Read from Command.canRun() (matches C# CommandToolStripButton.Update)
    // ========================================================================

    // Polymorphic commands (work for both VMs and Hosts)
    bool canShutdown = this->m_commands["Shutdown"]->CanRun();
    bool canReboot = this->m_commands["Reboot"]->CanRun();

    // VM-specific commands
    bool canStartVM = this->m_commands["StartVM"]->CanRun();
    bool canResume = this->m_commands["ResumeVM"]->CanRun();
    bool canSuspend = this->m_commands["SuspendVM"]->CanRun();
    bool canPause = this->m_commands["PauseVM"]->CanRun();
    bool canUnpause = this->m_commands["UnpauseVM"]->CanRun();
    bool canForceShutdown = this->m_commands["ForceShutdownVM"]->CanRun();
    bool canForceReboot = this->m_commands["ForceRebootVM"]->CanRun();

    const bool mixedVmTemplateSelection = this->mixedVmTemplateSelection();

    // Host-specific commands
    bool canPowerOnHost = this->m_commands["PowerOnHost"]->CanRun();

    // Container buttons availability (for future Docker support)
    bool containerButtonsAvailable = false; // TODO: Docker support

    // ========================================================================
    // MENU ITEMS - Read from Command.canRun() (matches C# MainMenuBar_MenuActivate)
    // ========================================================================

    // File menu
    this->ui->connectAction->setEnabled(true);
    this->ui->disconnectAction->setEnabled(this->m_commands["DisconnectHost"]->CanRun());
    this->ui->importAction->setEnabled(this->m_commands["ImportVM"]->CanRun());
    this->ui->exportAction->setEnabled(this->m_commands["ExportVM"]->CanRun());

    // Server menu - use the polymorphic Shutdown/Reboot commands
    this->ui->ReconnectToolStripMenuItem1->setEnabled(this->m_commands["ReconnectHost"]->CanRun());
    this->ui->DisconnectToolStripMenuItem->setEnabled(this->m_commands["DisconnectHost"]->CanRun());
    this->ui->connectAllToolStripMenuItem->setEnabled(this->m_commands["ConnectAllHosts"]->CanRun());
    this->ui->disconnectAllToolStripMenuItem->setEnabled(this->m_commands["DisconnectAllHosts"]->CanRun());
    this->ui->restartToolstackAction->setEnabled(this->m_commands["RestartToolstack"]->CanRun());
    this->ui->reconnectAsToolStripMenuItem->setEnabled(this->m_commands["HostReconnectAs"]->CanRun());
    this->ui->rebootAction->setEnabled(canReboot);           // Use same variable as toolbar
    this->ui->shutDownAction->setEnabled(canShutdown);       // Use same variable as toolbar
    this->ui->powerOnHostAction->setEnabled(canPowerOnHost); // Use same variable as toolbar
    this->ui->backupToolStripMenuItem->setEnabled(this->m_commands["BackupHost"]->CanRun());
    this->ui->restoreFromBackupToolStripMenuItem->setEnabled(this->m_commands["RestoreHostFromBackup"]->CanRun());
    this->ui->menuCertificate->setEnabled(this->m_commands["Certificate"]->CanRun());
    this->ui->toolStripMenuItemInstallCertificate->setEnabled(this->m_commands["InstallCertificate"]->CanRun());
    this->ui->toolStripMenuItemResetCertificate->setEnabled(this->m_commands["ResetCertificate"]->CanRun());
    this->ui->maintenanceModeToolStripMenuItem1->setText(this->m_commands["HostMaintenanceMode"]->MenuText());
    this->ui->maintenanceModeToolStripMenuItem1->setEnabled(this->m_commands["HostMaintenanceMode"]->CanRun());
    this->ui->controlDomainMemoryToolStripMenuItem->setEnabled(this->m_commands["ChangeControlDomainMemory"]->CanRun());
    this->ui->menuHostPassword->setEnabled(this->m_commands["HostPassword"]->CanRun());
    this->ui->ChangeRootPasswordToolStripMenuItem->setEnabled(this->m_commands["ChangeHostPassword"]->CanRun());
    this->ui->forgetSavedPasswordToolStripMenuItem->setEnabled(this->m_commands["ForgetSavedPassword"]->CanRun());
    this->ui->destroyServerToolStripMenuItem->setEnabled(this->m_commands["DestroyHost"]->CanRun());
    this->ui->removeHostToolStripMenuItem->setEnabled(this->m_commands["RemoveHost"]->CanRun());
    this->ui->ServerPropertiesToolStripMenuItem->setEnabled(this->m_commands["HostProperties"]->CanRun());

    // Pool menu
    AddHostToSelectedPoolCommand addHostToPoolCmd(this);
    this->ui->AddPoolToolStripMenuItem->setEnabled(this->m_commands["NewPool"]->CanRun());
    if (auto* addServerMenu = qobject_cast<AddHostToSelectedPoolMenu*>(this->m_addServerToPoolMenu))
        this->ui->addServerToolStripMenuItem->setEnabled(addServerMenu->CanRun());
    else
        this->ui->addServerToolStripMenuItem->setEnabled(addHostToPoolCmd.CanRun());

    if (auto* removeServerMenu = qobject_cast<PoolRemoveServerMenu*>(this->m_removeServerFromPoolMenu))
        this->ui->removeServerToolStripMenuItem->setEnabled(removeServerMenu->CanRun());
    else
        this->ui->removeServerToolStripMenuItem->setEnabled(this->m_commands["RemoveHostFromPool"]->CanRun());
    this->ui->deleteToolStripMenuItem->setEnabled(this->m_commands["DeletePool"]->CanRun());
    this->ui->poolReconnectAsToolStripMenuItem->setEnabled(this->m_commands["HostReconnectAs"]->CanRun());
    this->ui->poolDisconnectToolStripMenuItem->setEnabled(this->m_commands["DisconnectPool"]->CanRun());
    this->ui->manageVappsToolStripMenuItem->setEnabled(this->m_commands["ManageVApps"]->CanRun());
    this->ui->toolStripMenuItemHaConfigure->setEnabled(this->m_commands["HAConfigure"]->CanRun());
    this->ui->toolStripMenuItemHaDisable->setEnabled(this->m_commands["HADisable"]->CanRun());
    this->ui->menuDisasterRecovery->setEnabled(this->m_commands["DRConfigure"]->CanRun());
    this->ui->vmSnapshotSchedulesToolStripMenuItem->setEnabled(this->m_commands["ManageVMSS"]->CanRun());
    this->ui->exportResourceDataToolStripMenuItem->setEnabled(this->m_commands["ExportResourceReport"]->CanRun());
    this->ui->menuWorkloadBalancing->setEnabled(false);
    this->ui->makeStandaloneServerToolStripMenuItem->setEnabled(false);
    this->ui->changePoolPasswordToolStripMenuItem->setEnabled(this->m_commands["ChangeHostPassword"]->CanRun());
    this->ui->rotatePoolSecretToolStripMenuItem->setEnabled(this->m_commands["RotatePoolSecret"]->CanRun());
    EnableTlsVerificationCommand* enableTls = static_cast<EnableTlsVerificationCommand*>(this->m_commands["EnableTlsVerification"]);
    const QString enableTlsReason = enableTls->GetCantRunReason();
    this->ui->enableTlsVerificationToolStripMenuItem->setEnabled(enableTls->CanRun());
    this->ui->enableTlsVerificationToolStripMenuItem->setVisible(enableTls->CanRun() || !enableTlsReason.isEmpty());
    this->ui->enableTlsVerificationToolStripMenuItem->setToolTip(enableTlsReason);
    this->ui->enableTlsVerificationToolStripMenuItem->setStatusTip(enableTlsReason);
    this->ui->PoolPropertiesToolStripMenuItem->setEnabled(this->m_commands["PoolProperties"]->CanRun());
    this->ui->addServerToPoolMenuItem->setEnabled(this->m_addSelectedHostToPoolMenu && this->m_addSelectedHostToPoolMenu->CanRun());
    this->ui->menuItemRemoveFromPool->setEnabled(this->m_commands["RemoveHostFromPool"]->CanRun());

    // VM menu
    this->ui->newVmAction->setEnabled(this->m_commands["NewVM"]->CanRun());
    this->ui->startShutdownToolStripMenuItem->setEnabled(this->m_commands["VMLifeCycle"]->CanRun());
    this->ui->resumeOnToolStripMenuItem->setEnabled(!this->getSelectedVMs().isEmpty());
    this->ui->relocateToolStripMenuItem->setEnabled(!this->getSelectedVMs().isEmpty());
    this->ui->startOnHostToolStripMenuItem->setEnabled(!this->getSelectedVMs().isEmpty());
    this->ui->copyVMtoSharedStorageMenuItem->setEnabled(this->m_commands["CopyVM"]->CanRun());
    this->ui->MoveVMToolStripMenuItem->setEnabled(this->m_commands["MoveVM"]->CanRun());
    this->ui->MoveVMToolStripMenuItem->setText(this->m_commands["MoveVM"]->MenuText());
    this->ui->installToolsToolStripMenuItem->setEnabled(this->m_commands["InstallTools"]->CanRun());
    this->ui->disableCbtToolStripMenuItem->setEnabled(this->m_commands["DisableChangedBlockTracking"]->CanRun());
    this->ui->sendCtrlAltDelToolStripMenuItem->setEnabled(this->canSendCADToConsole());
    // C# uninstallToolStripMenuItem.Command = new DeleteVMCommand()
    this->ui->uninstallToolStripMenuItem->setEnabled(this->m_commands["DeleteVM"]->CanRun());
    this->ui->deleteVmToolStripMenuItem->setEnabled(this->m_commands["DeleteVM"]->CanRun());
    this->ui->VMPropertiesToolStripMenuItem->setEnabled(this->m_commands["VMProperties"]->CanRun());
    this->ui->snapshotToolStripMenuItem->setEnabled(this->m_commands["TakeSnapshot"]->CanRun());
    this->ui->convertToTemplateToolStripMenuItem->setEnabled(this->m_commands["ConvertVMToTemplate"]->CanRun());
    this->ui->exportToolStripMenuItem->setEnabled(this->m_commands["ExportVM"]->CanRun());
    this->ui->assignSnapshotScheduleToolStripMenuItem->setEnabled(this->m_commands["AssignToVMSS"]->CanRun());
    this->ui->assignToVappToolStripMenuItem->setEnabled(this->m_commands["AssignToVApp"]->CanRun());
    this->ui->vtpmManagerToolStripMenuItem->setEnabled(this->m_commands["Vtpm"]->CanRun());
    this->ui->enablePvsReadCachingToolStripMenuItem->setEnabled(false);
    this->ui->disablePvsReadCachingToolStripMenuItem->setEnabled(false);

    // Template menu
    this->ui->CreateVmFromTemplateToolStripMenuItem->setEnabled(this->m_commands["CreateVMFromTemplate"]->CanRun());
    this->ui->newVMFromTemplateToolStripMenuItem->setEnabled(this->m_commands["NewVMFromTemplate"]->CanRun());
    this->ui->InstantVmToolStripMenuItem->setEnabled(this->m_commands["InstantVMFromTemplate"]->CanRun());
    this->ui->exportTemplateToolStripMenuItem->setEnabled(this->m_commands["ExportTemplate"]->CanRun());
    this->ui->duplicateTemplateToolStripMenuItem->setEnabled(this->m_commands["CopyTemplate"]->CanRun());
    if (mixedVmTemplateSelection)
        this->ui->uninstallTemplateToolStripMenuItem->setEnabled(this->m_commands["DeleteVMsAndTemplates"]->CanRun());
    else
        this->ui->uninstallTemplateToolStripMenuItem->setEnabled(this->m_commands["DeleteTemplate"]->CanRun());
    this->ui->templatePropertiesToolStripMenuItem->setEnabled(this->m_commands["TemplateProperties"]->CanRun());

    // Storage menu
    this->ui->addVirtualDiskToolStripMenuItem->setEnabled(this->m_commands["AddVirtualDisk"]->CanRun());
    this->ui->attachVirtualDiskToolStripMenuItem->setEnabled(this->m_commands["AttachVirtualDisk"]->CanRun());
    this->ui->DetachStorageToolStripMenuItem->setEnabled(this->m_commands["DetachSR"]->CanRun());
    this->ui->ReattachStorageRepositoryToolStripMenuItem->setEnabled(this->m_commands["ReattachSR"]->CanRun());
    this->ui->ForgetStorageRepositoryToolStripMenuItem->setEnabled(this->m_commands["ForgetSR"]->CanRun());
    this->ui->DestroyStorageRepositoryToolStripMenuItem->setEnabled(this->m_commands["DestroySR"]->CanRun());
    this->ui->RepairStorageToolStripMenuItem->setEnabled(this->m_commands["RepairSR"]->CanRun());
    this->ui->reclaimFreedSpaceToolStripMenuItem->setEnabled(this->m_commands["TrimSR"]->CanRun());
    this->ui->DefaultSRToolStripMenuItem->setEnabled(this->m_commands["SetDefaultSR"]->CanRun());
    this->ui->newStorageRepositoryAction->setEnabled(this->m_commands["NewSR"]->CanRun());
    this->ui->SRPropertiesToolStripMenuItem->setEnabled(this->m_commands["StorageProperties"]->CanRun());

    // Network menu
    this->ui->newNetworkAction->setEnabled(this->m_commands["NewNetwork"]->CanRun());

    if (!hasToolbarSelection)
    {
        this->disableAllOperationButtons();
        return;
    }

    // Update button states (matches C# UpdateToolbarsCore visibility logic)

    // Start VM - visible when enabled
    this->ui->startVMAction->setEnabled(canStartVM);
    this->ui->startVMAction->setVisible(canStartVM);

    // Power On Host - visible when enabled
    this->ui->powerOnHostAction->setEnabled(canPowerOnHost);
    this->ui->powerOnHostAction->setVisible(canPowerOnHost);

    // Shutdown - show when enabled OR as fallback when no start buttons available
    // Matches C#: shutDownToolStripButton.Available = shutDownToolStripButton.Enabled || (!startVMToolStripButton.Available && !powerOnHostToolStripButton.Available && !containerButtonsAvailable)
    bool showShutdown = canShutdown || (!canStartVM && !canPowerOnHost && !containerButtonsAvailable);
    this->ui->shutDownAction->setEnabled(canShutdown);
    this->ui->shutDownAction->setVisible(showShutdown);

    // Reboot - show when enabled OR as fallback
    // Matches C#: RebootToolbarButton.Available = RebootToolbarButton.Enabled || !containerButtonsAvailable
    bool showReboot = canReboot || !containerButtonsAvailable;
    this->ui->rebootAction->setEnabled(canReboot);
    this->ui->rebootAction->setVisible(showReboot);

    // Resume - show when enabled
    this->ui->resumeAction->setEnabled(canResume);
    this->ui->resumeAction->setVisible(canResume);

    // Suspend - show if enabled OR if resume not visible
    // Matches C#: SuspendToolbarButton.Available = SuspendToolbarButton.Enabled || (!resumeToolStripButton.Available && !containerButtonsAvailable)
    bool showSuspend = canSuspend || (!canResume && !containerButtonsAvailable);
    this->ui->suspendAction->setEnabled(canSuspend);
    this->ui->suspendAction->setVisible(showSuspend);

    // Pause - show if enabled OR if unpause not visible
    // Matches C#: PauseVmToolbarButton.Available = PauseVmToolbarButton.Enabled || !UnpauseVmToolbarButton.Available
    bool showPause = canPause || !canUnpause;
    this->ui->pauseAction->setEnabled(canPause);
    this->ui->pauseAction->setVisible(showPause);

    // Unpause - show when enabled
    this->ui->unpauseAction->setEnabled(canUnpause);
    this->ui->unpauseAction->setVisible(canUnpause);

    // Force Shutdown - show based on Command.ShowOnMainToolBar property
    // Matches C#: ForceShutdownToolbarButton.Available = ((ForceVMShutDownCommand)ForceShutdownToolbarButton.Command).ShowOnMainToolBar
    bool hasCleanShutdown = false;
    bool hasCleanReboot = false;
    if (selectedType == XenObjectType::VM && connection && connection->GetCache())
    {
        QVariantMap vmData = connection->GetCache()->ResolveObjectData(XenObjectType::VM, objectRef);
        QVariantList allowedOps = vmData.value("allowed_operations", QVariantList()).toList();
        for (const QVariant& op : allowedOps)
        {
            if (op.toString() == "clean_shutdown")
                hasCleanShutdown = true;
            if (op.toString() == "clean_reboot")
                hasCleanReboot = true;
        }
    }
    bool showForceShutdown = canForceShutdown && !hasCleanShutdown;
    bool showForceReboot = canForceReboot && !hasCleanReboot;

    this->ui->forceShutdownAction->setEnabled(canForceShutdown);
    this->ui->forceShutdownAction->setVisible(showForceShutdown);

    this->ui->forceRebootAction->setEnabled(canForceReboot);
    this->ui->forceRebootAction->setVisible(showForceReboot);

}

void MainWindow::disableAllOperationButtons()
{
    // Disable and hide all VM/Host operation toolbar actions
    this->ui->shutDownAction->setEnabled(false);
    this->ui->shutDownAction->setVisible(false);
    this->ui->powerOnHostAction->setEnabled(false);
    this->ui->powerOnHostAction->setVisible(false);
    this->ui->startVMAction->setEnabled(false);
    this->ui->startVMAction->setVisible(false);
    this->ui->rebootAction->setEnabled(false);
    this->ui->rebootAction->setVisible(false);
    this->ui->resumeAction->setEnabled(false);
    this->ui->resumeAction->setVisible(false);
    this->ui->suspendAction->setEnabled(false);
    this->ui->suspendAction->setVisible(false);
    this->ui->pauseAction->setEnabled(false);
    this->ui->pauseAction->setVisible(false);
    this->ui->unpauseAction->setEnabled(false);
    this->ui->unpauseAction->setVisible(false);
    this->ui->forceShutdownAction->setEnabled(false);
    this->ui->forceShutdownAction->setVisible(false);
    this->ui->forceRebootAction->setEnabled(false);
    this->ui->forceRebootAction->setVisible(false);
}

void MainWindow::onBackButton()
{
    // Matches C# MainWindow.backButton_Click (History.Back(1))
    if (this->m_navigationHistory)
    {
        this->m_navigationHistory->back(1);
    }
}

void MainWindow::onForwardButton()
{
    // Matches C# MainWindow.forwardButton_Click (History.Forward(1))
    if (this->m_navigationHistory)
    {
        this->m_navigationHistory->forward(1);
    }
}

void MainWindow::UpdateHistoryButtons(bool canGoBack, bool canGoForward)
{
    // Update toolbar button enabled state based on history availability
    if (this->m_backButton)
        this->m_backButton->setEnabled(canGoBack);
    if (this->m_forwardButton)
        this->m_forwardButton->setEnabled(canGoForward);
}

// Navigation support for history (matches C# MainWindow)
void MainWindow::SelectObjectInTree(const QString& objectRef, const QString& objectType)
{
    // Find and select the tree item with matching objectRef
    QTreeWidgetItemIterator it(this->GetServerTreeWidget());
    while (*it)
    {
        QTreeWidgetItem* item = *it;
        QVariant data = item->data(0, Qt::UserRole);
        
        QSharedPointer<XenObject> obj = data.value<QSharedPointer<XenObject>>();
        if (obj && obj->OpaqueRef() == objectRef &&
            obj->GetObjectType() == XenObject::TypeFromString(objectType))
        {
            // Found the item - select it. Showing an object leaves search mode; if it is
            // already selected (e.g. Back from a search started on it) nothing else would
            // replace the search with its tabs.
            const bool wasSearchMode = this->m_searchMode;
            this->setSearchMode(false);
            if (wasSearchMode && this->GetServerTreeWidget()->currentItem() == item && item->isSelected())
            {
                this->m_lastSelectedRef.clear();
                this->onTreeItemSelected();
            } else
            {
                this->GetServerTreeWidget()->setCurrentItem(item);
            }
            this->GetServerTreeWidget()->scrollToItem(item);
            return;
        }
        ++it;
    }

    qWarning() << "NavigationHistory: Could not find object in tree:" << objectRef << "type:" << objectType;
}

void MainWindow::SetCurrentTab(const QString& tabName)
{
    // Find and activate tab by name
    for (int i = 0; i < this->ui->mainTabWidget->count(); ++i)
    {
        if (this->ui->mainTabWidget->tabText(i) == tabName)
        {
            this->ui->mainTabWidget->setCurrentIndex(i);
            return;
        }
    }

    // Tab not found - just keep current tab
    qDebug() << "NavigationHistory: Could not find tab:" << tabName;
}

// Toolbar VM operation button handlers (matches C# MainWindow toolbar command execution)
void MainWindow::onStartVMButton()
{
    // Matches C# StartVMCommand execution from toolbar
    StartVMCommand cmd(this);
    if (cmd.CanRun())
        cmd.Run();
}

void MainWindow::onShutDownButton()
{
    // Use polymorphic Shutdown command (handles both VMs and Hosts - matches C# ShutDownCommand)
    ShutdownHostCommand hostCmd(this, this);
    if (hostCmd.CanRun())
    {
        hostCmd.Run();
        return;
    }

    StopVMCommand vmCmd(this, this);
    if (vmCmd.CanRun())
    {
        vmCmd.Run();
        return;
    }

    if (this->m_commands.contains("Shutdown"))
        this->m_commands["Shutdown"]->Run();
}

void MainWindow::onRebootButton()
{
    // Use polymorphic Reboot command (handles both VMs and Hosts - matches C# RebootCommand pattern)
    RebootHostCommand hostCmd(this, this);
    if (hostCmd.CanRun())
    {
        hostCmd.Run();
        return;
    }

    RestartVMCommand vmCmd(this, this);
    if (vmCmd.CanRun())
    {
        vmCmd.Run();
        return;
    }

    if (this->m_commands.contains("Reboot"))
        this->m_commands["Reboot"]->Run();
}

void MainWindow::onResumeButton()
{
    // Matches C# ResumeVMCommand execution from toolbar
    ResumeVMCommand cmd(this);
    if (cmd.CanRun())
        cmd.Run();
}

void MainWindow::onSuspendButton()
{
    // Matches C# SuspendVMCommand execution from toolbar
    SuspendVMCommand cmd(this);
    if (cmd.CanRun())
        cmd.Run();
}

void MainWindow::onPauseButton()
{
    // Matches C# PauseVMCommand execution from toolbar
    PauseVMCommand cmd(this);
    if (cmd.CanRun())
        cmd.Run();
}

void MainWindow::onUnpauseButton()
{
    // Matches C# UnPauseVMCommand execution from toolbar
    UnpauseVMCommand cmd(this);
    if (cmd.CanRun())
        cmd.Run();
}

void MainWindow::onForceShutdownButton()
{
    // Matches C# ForceVMShutDownCommand execution from toolbar
    ForceShutdownVMCommand cmd(this);
    if (cmd.CanRun())
        cmd.Run();
}

void MainWindow::onForceRebootButton()
{
    // Matches C# ForceVMRebootCommand execution from toolbar
    ForceRebootVMCommand cmd(this);
    if (cmd.CanRun())
        cmd.Run();
}

// Toolbar Host operation button handlers
void MainWindow::onPowerOnHostButton()
{
    // Matches C# PowerOnHostCommand execution from toolbar
    PowerOnHostCommand cmd(this);
    if (cmd.CanRun())
        cmd.Run();
}

// Toolbar Container operation button handlers
void MainWindow::onStartContainerButton()
{
    // Matches C# StartDockerContainerCommand execution from toolbar
    // TODO: Implement Docker container commands
    QMessageBox::information(this, "Not Implemented", "Docker container operations will be implemented in a future update.");
}

void MainWindow::onStopContainerButton()
{
    // Matches C# StopDockerContainerCommand execution from toolbar
    QMessageBox::information(this, "Not Implemented", "Docker container operations will be implemented in a future update.");
}

void MainWindow::onRestartContainerButton()
{
    // Matches C# RestartDockerContainerCommand execution from toolbar
    QMessageBox::information(this, "Not Implemented", "Docker container operations will be implemented in a future update.");
}

void MainWindow::onPauseContainerButton()
{
    // Matches C# PauseDockerContainerCommand execution from toolbar
    QMessageBox::information(this, "Not Implemented", "Docker container operations will be implemented in a future update.");
}

void MainWindow::onResumeContainerButton()
{
    // Matches C# ResumeDockerContainerCommand execution from toolbar
    QMessageBox::information(this, "Not Implemented", "Docker container operations will be implemented in a future update.");
}

// ============================================================================
// Menu action slot handlers
// ============================================================================

// Server menu slots
void MainWindow::onReconnectHost()
{
    if (this->m_commands.contains("ReconnectHost"))
        this->m_commands["ReconnectHost"]->Run();
}

void MainWindow::onDisconnectHost()
{
    if (this->m_commands.contains("DisconnectHost"))
        this->m_commands["DisconnectHost"]->Run();
}

void MainWindow::onConnectAllHosts()
{
    if (this->m_commands.contains("ConnectAllHosts"))
        this->m_commands["ConnectAllHosts"]->Run();
}

void MainWindow::onDisconnectAllHosts()
{
    if (this->m_commands.contains("DisconnectAllHosts"))
        this->m_commands["DisconnectAllHosts"]->Run();
}

void MainWindow::onRestartToolstack()
{
    if (this->m_commands.contains("RestartToolstack"))
        this->m_commands["RestartToolstack"]->Run();
}

void MainWindow::onReconnectAs()
{
    if (this->m_commands.contains("HostReconnectAs"))
        this->m_commands["HostReconnectAs"]->Run();
}

void MainWindow::onInstallCertificate()
{
    if (this->m_commands.contains("InstallCertificate"))
        this->m_commands["InstallCertificate"]->Run();
}

void MainWindow::onResetCertificate()
{
    if (this->m_commands.contains("ResetCertificate"))
        this->m_commands["ResetCertificate"]->Run();
}

void MainWindow::onChangeServerPassword()
{
    if (this->m_commands.contains("ChangeHostPassword"))
        this->m_commands["ChangeHostPassword"]->Run();
}

void MainWindow::onControlDomainMemory()
{
    if (this->m_commands.contains("ChangeControlDomainMemory"))
        this->m_commands["ChangeControlDomainMemory"]->Run();
}

void MainWindow::onForgetSavedPassword()
{
    if (this->m_commands.contains("ForgetSavedPassword"))
        this->m_commands["ForgetSavedPassword"]->Run();
}

void MainWindow::onDestroyServer()
{
    if (this->m_commands.contains("DestroyHost"))
        this->m_commands["DestroyHost"]->Run();
}

void MainWindow::onRemoveHost()
{
    if (this->m_commands.contains("RemoveHost"))
        this->m_commands["RemoveHost"]->Run();
}

void MainWindow::onMaintenanceMode()
{
    if (this->m_commands.contains("HostMaintenanceMode"))
        this->m_commands["HostMaintenanceMode"]->Run();
}

void MainWindow::onServerProperties()
{
    if (this->m_commands.contains("HostProperties"))
        this->m_commands["HostProperties"]->Run();
}

// Pool menu slots
void MainWindow::onNewPool()
{
    if (this->m_commands.contains("NewPool"))
        this->m_commands["NewPool"]->Run();
}

void MainWindow::onDeletePool()
{
    if (this->m_commands.contains("DeletePool"))
        this->m_commands["DeletePool"]->Run();
}

void MainWindow::onHAConfigure()
{
    if (this->m_commands.contains("HAConfigure"))
        this->m_commands["HAConfigure"]->Run();
}

void MainWindow::onHADisable()
{
    if (this->m_commands.contains("HADisable"))
        this->m_commands["HADisable"]->Run();
}

void MainWindow::onDisconnectPool()
{
    if (this->m_commands.contains("DisconnectPool"))
        this->m_commands["DisconnectPool"]->Run();
}

void MainWindow::onPoolProperties()
{
    if (this->m_commands.contains("PoolProperties"))
        this->m_commands["PoolProperties"]->Run();
}

void MainWindow::onRotatePoolSecret()
{
    if (this->m_commands.contains("RotatePoolSecret"))
        this->m_commands["RotatePoolSecret"]->Run();
}

void MainWindow::onEjectFromPool()
{
    if (this->m_commands.contains("RemoveHostFromPool"))
        this->m_commands["RemoveHostFromPool"]->Run();
}

void MainWindow::onAddServerToPool()
{
    AddHostToSelectedPoolMenu menu(this, this);
    if (!menu.CanRun())
        return;

    menu.exec(QCursor::pos());
}

// VM menu slots
void MainWindow::onNewVM()
{
    if (this->m_commands.contains("NewVM"))
        this->m_commands["NewVM"]->Run();
}

void MainWindow::onStartShutdownVM()
{
    if (this->m_commands.contains("VMLifeCycle"))
        this->m_commands["VMLifeCycle"]->Run();
}

void MainWindow::onCopyVM()
{
    if (this->m_commands.contains("CopyVM"))
        this->m_commands["CopyVM"]->Run();
}

void MainWindow::onMoveVM()
{
    if (this->m_commands.contains("MoveVM"))
        this->m_commands["MoveVM"]->Run();
}

void MainWindow::onDeleteVM()
{
    if (this->m_commands.contains("DeleteVM"))
        this->m_commands["DeleteVM"]->Run();
}

void MainWindow::onDisableChangedBlockTracking()
{
    if (this->m_commands.contains("DisableChangedBlockTracking"))
        this->m_commands["DisableChangedBlockTracking"]->Run();
}

void MainWindow::onInstallTools()
{
    if (this->m_commands.contains("InstallTools"))
        this->m_commands["InstallTools"]->Run();
}

void MainWindow::onVMProperties()
{
    if (this->m_commands.contains("VMProperties"))
        this->m_commands["VMProperties"]->Run();
}

void MainWindow::onTakeSnapshot()
{
    if (this->m_commands.contains("TakeSnapshot"))
        this->m_commands["TakeSnapshot"]->Run();
}

void MainWindow::onConvertToTemplate()
{
    if (this->m_commands.contains("ConvertVMToTemplate"))
        this->m_commands["ConvertVMToTemplate"]->Run();
}

void MainWindow::onExportVM()
{
    if (this->m_commands.contains("ExportVM"))
        this->m_commands["ExportVM"]->Run();
}

// Template menu slots
void MainWindow::onNewVMFromTemplate()
{
    if (this->m_commands.contains("NewVMFromTemplate"))
        this->m_commands["NewVMFromTemplate"]->Run();
}

void MainWindow::onInstantVM()
{
    if (this->m_commands.contains("InstantVMFromTemplate"))
        this->m_commands["InstantVMFromTemplate"]->Run();
}

void MainWindow::onExportTemplate()
{
    if (this->m_commands.contains("ExportTemplate"))
        this->m_commands["ExportTemplate"]->Run();
}

void MainWindow::onDuplicateTemplate()
{
    if (this->m_commands.contains("CopyTemplate"))
        this->m_commands["CopyTemplate"]->Run();
}

void MainWindow::onDeleteTemplate()
{
    const bool mixedVmTemplateSelection = this->mixedVmTemplateSelection();

    if (mixedVmTemplateSelection)
    {
        if (this->m_commands.contains("DeleteVMsAndTemplates"))
            this->m_commands["DeleteVMsAndTemplates"]->Run();
        return;
    }

    if (this->m_commands.contains("DeleteTemplate"))
        this->m_commands["DeleteTemplate"]->Run();
}

void MainWindow::onTemplateProperties()
{
    if (this->m_commands.contains("TemplateProperties"))
        this->m_commands["TemplateProperties"]->Run();
}

// Storage menu slots
void MainWindow::onAddVirtualDisk()
{
    if (this->m_commands.contains("AddVirtualDisk"))
        this->m_commands["AddVirtualDisk"]->Run();
}

void MainWindow::onAttachVirtualDisk()
{
    if (this->m_commands.contains("AttachVirtualDisk"))
        this->m_commands["AttachVirtualDisk"]->Run();
}

void MainWindow::onDetachSR()
{
    if (this->m_commands.contains("DetachSR"))
        this->m_commands["DetachSR"]->Run();
}

void MainWindow::onReattachSR()
{
    if (this->m_commands.contains("ReattachSR"))
        this->m_commands["ReattachSR"]->Run();
}

void MainWindow::onForgetSR()
{
    if (this->m_commands.contains("ForgetSR"))
        this->m_commands["ForgetSR"]->Run();
}

void MainWindow::onDestroySR()
{
    if (this->m_commands.contains("DestroySR"))
        this->m_commands["DestroySR"]->Run();
}

void MainWindow::onRepairSR()
{
    if (this->m_commands.contains("RepairSR"))
        this->m_commands["RepairSR"]->Run();
}

void MainWindow::onSetDefaultSR()
{
    if (this->m_commands.contains("SetDefaultSR"))
        this->m_commands["SetDefaultSR"]->Run();
}

void MainWindow::onTrimSR()
{
    if (this->m_commands.contains("TrimSR"))
        this->m_commands["TrimSR"]->Run();
}

void MainWindow::onNewSR()
{
    if (this->m_commands.contains("NewSR"))
        this->m_commands["NewSR"]->Run();
}

void MainWindow::onStorageProperties()
{
    if (this->m_commands.contains("StorageProperties"))
        this->m_commands["StorageProperties"]->Run();
}

// Network menu slots
void MainWindow::onNewNetwork()
{
    if (this->m_commands.contains("NewNetwork"))
        this->m_commands["NewNetwork"]->Run();
}

QList<QSharedPointer<VM>> MainWindow::getSelectedVMs() const
{
    return this->m_selectionManager ? this->m_selectionManager->SelectedVMs() : QList<QSharedPointer<VM>>();
}

QList<QSharedPointer<Host>> MainWindow::getSelectedHosts() const
{
    return this->m_selectionManager ? this->m_selectionManager->SelectedHosts() : QList<QSharedPointer<Host>>();
}

// ============================================================================
// Command System (matches C# SelectionManager.BindTo pattern)
// ============================================================================

void MainWindow::initializeCommands()
{
    // Polymorphic commands (handle both VMs and Hosts - matches C# ShutDownCommand/RebootCommand)
    this->m_commands["Shutdown"] = new ShutdownCommand(this, this);
    this->m_commands["Reboot"] = new RebootCommand(this, this);

    // Server/Host commands
    this->m_commands["ReconnectHost"] = new ReconnectHostCommand(this, this);
    this->m_commands["DisconnectHost"] = new DisconnectHostCommand(this, this);
    this->m_commands["ConnectAllHosts"] = new ConnectAllHostsCommand(this, this);
    this->m_commands["DisconnectAllHosts"] = new DisconnectAllHostsCommand(this, this);
    this->m_commands["RestartToolstack"] = new RestartToolstackCommand(this, this);
    this->m_commands["BackupHost"] = new BackupHostCommand(this, this);
    this->m_commands["RestoreHostFromBackup"] = new RestoreHostFromBackupCommand(this, this);
    this->m_commands["HostReconnectAs"] = new HostReconnectAsCommand(this, this);
    this->m_commands["RebootHost"] = new RebootHostCommand(this, this);
    this->m_commands["ShutdownHost"] = new ShutdownHostCommand(this, this);
    this->m_commands["PowerOnHost"] = new PowerOnHostCommand(this, this);
    this->m_commands["HostMaintenanceMode"] = new HostMaintenanceModeCommand(this, this);
    this->m_commands["Certificate"] = new CertificateCommand(this, this);
    this->m_commands["InstallCertificate"] = new InstallCertificateCommand(this, this);
    this->m_commands["ResetCertificate"] = new ResetCertificateCommand(this, this);
    this->m_commands["HostPassword"] = new HostPasswordCommand(this, this);
    this->m_commands["ChangeHostPassword"] = new ChangeHostPasswordCommand(this, this);
    this->m_commands["ChangeControlDomainMemory"] = new ChangeControlDomainMemoryCommand(this, this);
    this->m_commands["ForgetSavedPassword"] = new ForgetSavedPasswordCommand(this, this);
    this->m_commands["DestroyHost"] = new DestroyHostCommand(this, this);
    this->m_commands["RemoveHost"] = new RemoveHostCommand(this, this);
    this->m_commands["HostProperties"] = new HostPropertiesCommand(this, this);

    // Pool commands
    this->m_commands["NewPool"] = new NewPoolCommand(this, this);
    this->m_commands["DeletePool"] = new DeletePoolCommand(this, this);
    this->m_commands["HAConfigure"] = new HAConfigureCommand(this, this);
    this->m_commands["ManageVApps"] = new ManageVMGroupsCommand(VMGroup::Kind::VMAppliance, this, this);
    this->m_commands["AssignToVApp"] = new AssignToGroupCommand(VMGroup::Kind::VMAppliance, this, this);
    this->m_commands["ManageVMSS"] = new ManageVMGroupsCommand(VMGroup::Kind::VMSS, this, this);
    this->m_commands["AssignToVMSS"] = new AssignToGroupCommand(VMGroup::Kind::VMSS, this, this);
    this->m_commands["HADisable"] = new HADisableCommand(this, this);
    this->m_commands["DRConfigure"] = new DRConfigureCommand(this, this);
    this->m_commands["DisasterRecovery"] = new DisasterRecoveryCommand(this, this);
    this->m_commands["DisconnectPool"] = new DisconnectPoolCommand(this, this);
    this->m_commands["RotatePoolSecret"] = new RotatePoolSecretCommand(this, this);
    this->m_commands["EnableTlsVerification"] = new EnableTlsVerificationCommand(this, this);
    this->m_commands["ExportResourceReport"] = new ExportResourceReportCommand(this, this);
    this->m_commands["PoolProperties"] = new PoolPropertiesCommand(this, this);
    this->m_commands["RemoveHostFromPool"] = new RemoveHostFromPoolCommand(this, this);

    // VM commands
    this->m_commands["StartVM"] = new StartVMCommand(this, this);
    this->m_commands["StopVM"] = new StopVMCommand(this, this);
    this->m_commands["RestartVM"] = new RestartVMCommand(this, this);
    this->m_commands["SuspendVM"] = new SuspendVMCommand(this, this);
    this->m_commands["ResumeVM"] = new ResumeVMCommand(this, this);
    this->m_commands["PauseVM"] = new PauseVMCommand(this, this);
    this->m_commands["UnpauseVM"] = new UnpauseVMCommand(this, this);
    this->m_commands["ForceShutdownVM"] = new ForceShutdownVMCommand(this, this);
    this->m_commands["ForceRebootVM"] = new ForceRebootVMCommand(this, this);
    this->m_commands["VMRecoveryMode"] = new VMRecoveryModeCommand(this, this);
    this->m_commands["DisableChangedBlockTracking"] = new DisableChangedBlockTrackingCommand(this, this);
    this->m_commands["Vtpm"] = new VtpmCommand(this, this);
    this->m_commands["VappStart"] = new VappStartCommand(this, this);
    this->m_commands["VappShutDown"] = new VappShutDownCommand(this, this);
    this->m_commands["CloneVM"] = new CloneVMCommand(this, this);
    this->m_commands["VMLifeCycle"] = new VMLifeCycleCommand(this, this);
    this->m_commands["CopyVM"] = new CopyVMCommand(this, this);
    this->m_commands["MoveVM"] = new MoveVMCommand(this, this);
    this->m_commands["InstallTools"] = new InstallToolsCommand(this, this);
    this->m_commands["DeleteVM"] = new DeleteVMCommand(this, this);
    this->m_commands["DeleteVMsAndTemplates"] = new DeleteVMsAndTemplatesCommand(this, this);
    this->m_commands["ConvertVMToTemplate"] = new ConvertVMToTemplateCommand(this, this);
    this->m_commands["ExportVM"] = new ExportVMCommand(this, this);
    this->m_commands["NewVM"] = new NewVMCommand(this);
    this->m_commands["VMProperties"] = new VMPropertiesCommand(this);
    this->m_commands["TakeSnapshot"] = new TakeSnapshotCommand(this);
    this->m_commands["DeleteSnapshot"] = new DeleteSnapshotCommand(this);
    this->m_commands["RevertToSnapshot"] = new RevertToSnapshotCommand(this);
    this->m_commands["ImportVM"] = new ImportVMCommand(this);

    // Template commands
    this->m_commands["CreateVMFromTemplate"] = new CreateVMFromTemplateCommand(this, this);
    this->m_commands["NewVMFromTemplate"] = new NewVMFromTemplateCommand(this, this);
    this->m_commands["InstantVMFromTemplate"] = new InstantVMFromTemplateCommand(this, this);
    this->m_commands["CopyTemplate"] = new CopyTemplateCommand(this, this);
    this->m_commands["DeleteTemplate"] = new DeleteTemplateCommand(this, this);
    this->m_commands["ExportTemplate"] = new ExportTemplateCommand(this, this);
    this->m_commands["TemplateProperties"] = new TemplatePropertiesCommand(this, this);

    // Storage commands
    this->m_commands["RepairSR"] = new RepairSRCommand(this, this);
    this->m_commands["DetachSR"] = new DetachSRCommand(this, this);
    this->m_commands["SetDefaultSR"] = new SetDefaultSRCommand(this, this);
    this->m_commands["NewSR"] = new NewSRCommand(this, this);
    this->m_commands["StorageProperties"] = new StoragePropertiesCommand(this, this);
    this->m_commands["AddVirtualDisk"] = new AddVirtualDiskCommand(this, this);
    this->m_commands["AttachVirtualDisk"] = new AttachVirtualDiskCommand(this, this);
    this->m_commands["ReattachSR"] = new ReattachSRCommand(this, this);
    this->m_commands["ForgetSR"] = new ForgetSRCommand(this, this);
    this->m_commands["DestroySR"] = new DestroySRCommand(this, this);
    this->m_commands["TrimSR"] = new TrimSRCommand(this, this);

    // Network commands
    this->m_commands["NewNetwork"] = new NewNetworkCommand(this, this);
    this->m_commands["NetworkProperties"] = new NetworkPropertiesCommand(this, this);

    // Folder/tag commands
    this->m_commands["NewFolder"] = new NewFolderCommand(this, this);
    this->m_commands["DeleteFolder"] = new DeleteFolderCommand(this, this);
    this->m_commands["RenameFolder"] = new RenameFolderCommand(this, this);
    this->m_commands["RemoveFromFolder"] = new RemoveFromFolderCommand(this, this);
    this->m_commands["EditTags"] = new EditTagsCommand(this, this);
    this->m_commands["DeleteTag"] = new DeleteTagCommand(this, this);
    this->m_commands["RenameTag"] = new RenameTagCommand(this, this);

    qDebug() << "Initialized" << this->m_commands.size() << "commands";
}

void MainWindow::connectMenuActions()
{
    // File menu actions (connectAction/importAction/exportAction/exitAction are wired in mainwindow.ui)
    connect(this->ui->disconnectAction, &QAction::triggered, this, &MainWindow::onDisconnectHost);

    if (!this->m_createVmFromTemplateMenu)
    {
        this->m_createVmFromTemplateMenu = new QMenu(this);
        this->m_createVmFromTemplateMenu->addAction(this->ui->newVMFromTemplateToolStripMenuItem);
        this->m_createVmFromTemplateMenu->addAction(this->ui->InstantVmToolStripMenuItem);
        this->ui->CreateVmFromTemplateToolStripMenuItem->setMenu(this->m_createVmFromTemplateMenu);
        this->ui->menuTemplates->removeAction(this->ui->newVMFromTemplateToolStripMenuItem);
        this->ui->menuTemplates->removeAction(this->ui->InstantVmToolStripMenuItem);
    }

    if (!this->m_addServerToPoolMenu)
    {
        this->m_addServerToPoolMenu = new AddHostToSelectedPoolMenu(this, this);
        this->ui->addServerToolStripMenuItem->setMenu(this->m_addServerToPoolMenu);
    }

    if (!this->m_addSelectedHostToPoolMenu)
    {
        this->m_addSelectedHostToPoolMenu = new AddSelectedHostToPoolMenu(this, this);
        this->ui->addServerToPoolMenuItem->setMenu(this->m_addSelectedHostToPoolMenu);
    }

    if (!this->ui->assignToVappToolStripMenuItem->menu())
        this->ui->assignToVappToolStripMenuItem->setMenu(new AssignToGroupMenu(VMGroup::Kind::VMAppliance, this, this));
    if (!this->ui->assignSnapshotScheduleToolStripMenuItem->menu())
        this->ui->assignSnapshotScheduleToolStripMenuItem->setMenu(new AssignToGroupMenu(VMGroup::Kind::VMSS, this, this));

    if (!this->m_removeServerFromPoolMenu)
    {
        this->m_removeServerFromPoolMenu = new PoolRemoveServerMenu(this, this);
        this->ui->removeServerToolStripMenuItem->setMenu(this->m_removeServerFromPoolMenu);
    }

    // Server menu actions
    connect(this->ui->ReconnectToolStripMenuItem1, &QAction::triggered, this, &MainWindow::onReconnectHost);
    connect(this->ui->DisconnectToolStripMenuItem, &QAction::triggered, this, &MainWindow::onDisconnectHost);
    connect(this->ui->connectAllToolStripMenuItem, &QAction::triggered, this, &MainWindow::onConnectAllHosts);
    connect(this->ui->disconnectAllToolStripMenuItem, &QAction::triggered, this, &MainWindow::onDisconnectAllHosts);
    connect(this->ui->restartToolstackAction, &QAction::triggered, this, &MainWindow::onRestartToolstack);
    connect(this->ui->backupToolStripMenuItem, &QAction::triggered, this, [this]() { this->m_commands["BackupHost"]->Run(); });
    connect(this->ui->restoreFromBackupToolStripMenuItem, &QAction::triggered, this, [this]() { this->m_commands["RestoreHostFromBackup"]->Run(); });
    connect(this->ui->reconnectAsToolStripMenuItem, &QAction::triggered, this, &MainWindow::onReconnectAs);
    connect(this->ui->toolStripMenuItemInstallCertificate, &QAction::triggered, this, &MainWindow::onInstallCertificate);
    connect(this->ui->toolStripMenuItemResetCertificate, &QAction::triggered, this, &MainWindow::onResetCertificate);
    connect(this->ui->controlDomainMemoryToolStripMenuItem, &QAction::triggered, this, &MainWindow::onControlDomainMemory);
    connect(this->ui->ChangeRootPasswordToolStripMenuItem, &QAction::triggered, this, &MainWindow::onChangeServerPassword);
    connect(this->ui->forgetSavedPasswordToolStripMenuItem, &QAction::triggered, this, &MainWindow::onForgetSavedPassword);
    connect(this->ui->destroyServerToolStripMenuItem, &QAction::triggered, this, &MainWindow::onDestroyServer);
    connect(this->ui->removeHostToolStripMenuItem, &QAction::triggered, this, &MainWindow::onRemoveHost);
    // Note: rebootAction, shutDownAction, powerOnHostAction are connected in initializeToolbar()
    // to avoid duplicate connections (toolbar and menu share the same QAction)
    connect(this->ui->maintenanceModeToolStripMenuItem1, &QAction::triggered, this, &MainWindow::onMaintenanceMode);
    connect(this->ui->ServerPropertiesToolStripMenuItem, &QAction::triggered, this, &MainWindow::onServerProperties);

    // Pool menu actions
    connect(this->ui->AddPoolToolStripMenuItem, &QAction::triggered, this, &MainWindow::onNewPool);
    connect(this->ui->addPoolAction, &QAction::triggered, this, &MainWindow::onNewPool);
    connect(this->ui->poolReconnectAsToolStripMenuItem, &QAction::triggered, this, &MainWindow::onReconnectAs);
    connect(this->ui->poolDisconnectToolStripMenuItem, &QAction::triggered, this, &MainWindow::onDisconnectPool);
    connect(this->ui->deleteToolStripMenuItem, &QAction::triggered, this, &MainWindow::onDeletePool);
    connect(this->ui->toolStripMenuItemHaConfigure, &QAction::triggered, this, &MainWindow::onHAConfigure);
    connect(this->ui->manageVappsToolStripMenuItem, &QAction::triggered, this, [this]()
    {
        if (this->m_commands["ManageVApps"]->CanRun())
            this->m_commands["ManageVApps"]->Run();
    });
    connect(this->ui->vmSnapshotSchedulesToolStripMenuItem, &QAction::triggered, this, [this]()
    {
        if (this->m_commands["ManageVMSS"]->CanRun())
            this->m_commands["ManageVMSS"]->Run();
    });
    connect(this->ui->toolStripMenuItemHaDisable, &QAction::triggered, this, &MainWindow::onHADisable);
    connect(this->ui->drConfigureToolStripMenuItem, &QAction::triggered, this, [this]() { this->m_commands["DRConfigure"]->Run(); });
    connect(this->ui->drWizardToolStripMenuItem, &QAction::triggered, this, [this]() { this->m_commands["DisasterRecovery"]->Run(); });
    connect(this->ui->changePoolPasswordToolStripMenuItem, &QAction::triggered, this, &MainWindow::onChangeServerPassword);
    connect(this->ui->rotatePoolSecretToolStripMenuItem, &QAction::triggered, this, &MainWindow::onRotatePoolSecret);
    connect(this->ui->exportResourceDataToolStripMenuItem, &QAction::triggered, this, [this]() { this->m_commands["ExportResourceReport"]->Run(); });
    connect(this->ui->enableTlsVerificationToolStripMenuItem, &QAction::triggered, this, [this]() { this->m_commands["EnableTlsVerification"]->Run(); });
    connect(this->ui->PoolPropertiesToolStripMenuItem, &QAction::triggered, this, &MainWindow::onPoolProperties);
    connect(this->ui->menuItemRemoveFromPool, &QAction::triggered, this, &MainWindow::onEjectFromPool);

    // VM menu actions
    // Note: newVmAction is connected in initializeToolbar() (toolbar and menu share the same QAction)
    connect(this->ui->menuVM, &QMenu::aboutToShow, this, &MainWindow::refreshVmMenu);
    connect(this->ui->copyVMtoSharedStorageMenuItem, &QAction::triggered, this, &MainWindow::onCopyVM);
    connect(this->ui->MoveVMToolStripMenuItem, &QAction::triggered, this, &MainWindow::onMoveVM);
    connect(this->ui->deleteVmToolStripMenuItem, &QAction::triggered, this, &MainWindow::onDeleteVM);
    connect(this->ui->disableCbtToolStripMenuItem, &QAction::triggered, this, &MainWindow::onDisableChangedBlockTracking);
    connect(this->ui->vtpmManagerToolStripMenuItem, &QAction::triggered, this, [this]()
    {
        this->m_commands["Vtpm"]->Run();
    });
    connect(this->ui->installToolsToolStripMenuItem, &QAction::triggered, this, &MainWindow::onInstallTools);
    connect(this->ui->sendCtrlAltDelToolStripMenuItem, &QAction::triggered, this, &MainWindow::sendCADToConsole);
    connect(this->ui->importSearchAction, &QAction::triggered, this, [this]() { this->ImportSearch(this); });
    // C# MainMenuBar_MenuActivate re-evaluates it whenever the menu opens (power state and
    // tab can change without a selection change)
    connect(this->ui->menuVM, &QMenu::aboutToShow, this, [this]()
    {
        this->ui->sendCtrlAltDelToolStripMenuItem->setEnabled(this->canSendCADToConsole());
    });
    connect(this->ui->uninstallToolStripMenuItem, &QAction::triggered, this, &MainWindow::onDeleteVM);
    connect(this->ui->VMPropertiesToolStripMenuItem, &QAction::triggered, this, &MainWindow::onVMProperties);
    connect(this->ui->snapshotToolStripMenuItem, &QAction::triggered, this, &MainWindow::onTakeSnapshot);
    connect(this->ui->convertToTemplateToolStripMenuItem, &QAction::triggered, this, &MainWindow::onConvertToTemplate);
    connect(this->ui->exportToolStripMenuItem, &QAction::triggered, this, &MainWindow::onExportVM);
    connect(this->ui->vmRecoveryModeAction, &QAction::triggered, this, [this]() {
        VMRecoveryModeCommand cmd(this);
        if (cmd.CanRun())
            cmd.Run();
    });
    connect(this->ui->vappStartAction, &QAction::triggered, this, [this]() {
        VappStartCommand cmd(this);
        if (cmd.CanRun())
            cmd.Run();
    });
    connect(this->ui->vappShutdownAction, &QAction::triggered, this, [this]() {
        VappShutDownCommand cmd(this);
        if (cmd.CanRun())
            cmd.Run();
    });

    // Template menu actions
    connect(this->ui->newVMFromTemplateToolStripMenuItem, &QAction::triggered, this, &MainWindow::onNewVMFromTemplate);
    connect(this->ui->InstantVmToolStripMenuItem, &QAction::triggered, this, &MainWindow::onInstantVM);
    connect(this->ui->exportTemplateToolStripMenuItem, &QAction::triggered, this, &MainWindow::onExportTemplate);
    connect(this->ui->duplicateTemplateToolStripMenuItem, &QAction::triggered, this, &MainWindow::onDuplicateTemplate);
    connect(this->ui->uninstallTemplateToolStripMenuItem, &QAction::triggered, this, &MainWindow::onDeleteTemplate);
    connect(this->ui->templatePropertiesToolStripMenuItem, &QAction::triggered, this, &MainWindow::onTemplateProperties);

    // Storage menu actions
    connect(this->ui->addVirtualDiskToolStripMenuItem, &QAction::triggered, this, &MainWindow::onAddVirtualDisk);
    connect(this->ui->attachVirtualDiskToolStripMenuItem, &QAction::triggered, this, &MainWindow::onAttachVirtualDisk);
    connect(this->ui->DetachStorageToolStripMenuItem, &QAction::triggered, this, &MainWindow::onDetachSR);
    connect(this->ui->ReattachStorageRepositoryToolStripMenuItem, &QAction::triggered, this, &MainWindow::onReattachSR);
    connect(this->ui->ForgetStorageRepositoryToolStripMenuItem, &QAction::triggered, this, &MainWindow::onForgetSR);
    connect(this->ui->DestroyStorageRepositoryToolStripMenuItem, &QAction::triggered, this, &MainWindow::onDestroySR);
    connect(this->ui->RepairStorageToolStripMenuItem, &QAction::triggered, this, &MainWindow::onRepairSR);
    connect(this->ui->reclaimFreedSpaceToolStripMenuItem, &QAction::triggered, this, &MainWindow::onTrimSR);
    connect(this->ui->DefaultSRToolStripMenuItem, &QAction::triggered, this, &MainWindow::onSetDefaultSR);
    connect(this->ui->newStorageRepositoryAction, &QAction::triggered, this, &MainWindow::onNewSR);
    connect(this->ui->SRPropertiesToolStripMenuItem, &QAction::triggered, this, &MainWindow::onStorageProperties);

    // Network menu actions
    connect(this->ui->newNetworkAction, &QAction::triggered, this, &MainWindow::onNewNetwork);

    // View menu actions (filters)
    connect(this->ui->viewTemplatesAction, &QAction::toggled, this, &MainWindow::onViewTemplatesToggled);
    connect(this->ui->viewCustomTemplatesAction, &QAction::toggled, this, &MainWindow::onViewCustomTemplatesToggled);
    connect(this->ui->viewLocalStorageAction, &QAction::toggled, this, &MainWindow::onViewLocalStorageToggled);
    connect(this->ui->viewShowHiddenObjectsAction, &QAction::toggled, this, &MainWindow::onViewShowHiddenObjectsToggled);
    connect(this->ui->viewShowAllServerEventsAction, &QAction::toggled, this, &MainWindow::onViewShowAllServerEventsToggled);

    qDebug() << "Connected menu actions to command slots";
}

void MainWindow::refreshVmMenu()
{
    StartVMCommand startCmd(this);
    ResumeVMCommand resumeCmd(this);
    SuspendVMCommand suspendCmd(this);
    VMRecoveryModeCommand recoveryCmd(this);
    ForceShutdownVMCommand forceShutdownCmd(this);
    ForceRebootVMCommand forceRebootCmd(this);
    VappStartCommand vappStartCmd(this);
    VappShutDownCommand vappShutdownCmd(this);

    this->ui->startVMAction->setEnabled(startCmd.CanRun());
    // Shared with the Server menu and the toolbar, so they have to work for servers as well
    this->ui->shutDownAction->setEnabled(this->m_commands["Shutdown"]->CanRun());
    this->ui->resumeAction->setEnabled(resumeCmd.CanRun());
    this->ui->suspendAction->setEnabled(suspendCmd.CanRun());
    this->ui->rebootAction->setEnabled(this->m_commands["Reboot"]->CanRun());
    this->ui->vmRecoveryModeAction->setEnabled(recoveryCmd.CanRun());
    this->ui->forceShutdownMenuAction->setEnabled(forceShutdownCmd.CanRun());
    this->ui->forceRebootMenuAction->setEnabled(forceRebootCmd.CanRun());
    this->ui->vappStartAction->setEnabled(vappStartCmd.CanRun());
    this->ui->vappShutdownAction->setEnabled(vappShutdownCmd.CanRun());

    auto rebuildOperationMenu = [this](QAction* action, QMenu*& menu, VMOperationMenu::Operation operation)
    {
        if (!action)
            return;

        if (menu)
        {
            delete menu;
            menu = nullptr;
        }

        const QList<QSharedPointer<VM>> selectedVms = this->getSelectedVMs();
        if (selectedVms.isEmpty())
        {
            action->setMenu(nullptr);
            action->setEnabled(false);
            return;
        }

        menu = new VMOperationMenu(this, selectedVms, operation, this);
        action->setMenu(menu);
        action->setEnabled(true);
    };

    rebuildOperationMenu(this->ui->resumeOnToolStripMenuItem, this->m_resumeOnServerMenu, VMOperationMenu::Operation::ResumeOn);
    rebuildOperationMenu(this->ui->relocateToolStripMenuItem, this->m_migrateToServerMenu, VMOperationMenu::Operation::Migrate);
    rebuildOperationMenu(this->ui->startOnHostToolStripMenuItem, this->m_startOnServerMenu, VMOperationMenu::Operation::StartOn);
}

void MainWindow::on_actionCheck_for_leaks_triggered()
{
    QMessageBox::information(this, "Number of objects in memory", "Total actions: " + QString::number(AsyncOperation::GetTotalActionsCount()) + "\n"
                                                                  "Total objects: " + QString::number(XenObject::GetTotalObjectsCount()) + "\n\n"
                                                                  "Note: there is a leak only if these numbers keep growing significantly over time, it's normal for them to be non-zero");
}
