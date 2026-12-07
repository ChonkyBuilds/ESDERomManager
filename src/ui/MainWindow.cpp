#include "ui/MainWindow.hpp"

#include "app/AppSettings.hpp"
#include "esde/Collections.hpp"
#include "library/LibraryScanner.hpp"
#include "sync/SyncJob.hpp"
#include "ui/AppsWidget.hpp"
#include "ui/BusyDialog.hpp"
#include "ui/DeviceController.hpp"
#include "ui/DeviceManagerDialog.hpp"
#include "ui/DevicePathsDialog.hpp"
#include "ui/FileManagerWidget.hpp"
#include "ui/GameDetailsPanel.hpp"
#include "ui/GameFilterProxy.hpp"
#include "ui/GameTableModel.hpp"
#include "ui/MediaCompareDialog.hpp"
#include "ui/LibrarySetupDialog.hpp"
#include "ui/SettingsDialog.hpp"
#include "ui/SidebarTree.hpp"
#include "ui/SyncPreviewDialog.hpp"
#include "ui/TransferProgressDialog.hpp"
#include "util/Format.hpp"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSplitter>
#include <QStandardItemModel>
#include <QStatusBar>
#include <QStyle>
#include <QTabWidget>
#include <QTableView>
#include <QToolBar>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent>

namespace
{
QSet<QString> toSet(const QStringList& list)
{
    return QSet<QString>(list.begin(), list.end());
}
} // namespace

MainWindow::MainWindow()
{
    setWindowTitle(QStringLiteral("ESDE ROM Manager"));
    resize(1400, 860);
    m_device = new DeviceController(this);
    m_summaryTimer.setSingleShot(true);
    m_summaryTimer.setInterval(30);
    connect(&m_summaryTimer, &QTimer::timeout, this, &MainWindow::updateSummary);

    buildUi();
    buildMenus();

    connect(m_device, &DeviceController::devicesChanged, this, &MainWindow::onDevicesChanged);
    connect(m_device, &DeviceController::currentDeviceChanged, this, &MainWindow::onCurrentDeviceChanged);
    connect(m_device, &DeviceController::profileNeeded, this, &MainWindow::onProfileNeeded);
    connect(m_device, &DeviceController::stateChanged, this, &MainWindow::applyDeviceStateToModel);
    connect(m_device, &DeviceController::scanningChanged, this, [this](bool) { updateActions(); scheduleSummary(); });
    connect(m_device, &DeviceController::statusMessage, this, [this](const QString& m) { m_statusText->setText(m); });
    m_busyDialog = new BusyDialog(this);
    connect(m_device, &DeviceController::busyChanged, this,
            [this]() { m_busyDialog->setBusy(m_device->isBusy(), m_device->busyText(), m_device->busyDetail()); });
    connect(m_busyDialog, &BusyDialog::cancelRequested, m_device, &DeviceController::cancel);
    connect(m_device, &DeviceController::serverStatusChanged, this, [this](bool running, const QString& message) {
        if (!running)
            m_statusText->setText(message);
        onDevicesChanged();
    });

    const QByteArray geometry = AppSettings::windowState(QStringLiteral("geometry"));
    if (!geometry.isEmpty())
        restoreGeometry(geometry);
    QHeaderView* tableHeader = m_table->horizontalHeader();
    const QByteArray header = AppSettings::windowState(QStringLiteral("tableHeader"));
    if (!header.isEmpty())
        tableHeader->restoreState(header);
    // The collection column is the last logical column, so that older saved states still fit; it belongs next to the
    // name (a state saved before it existed puts it at the end).
    if (tableHeader->visualIndex(GameTableModel::ColCollection) == GameTableModel::ColCount - 1)
        tableHeader->moveSection(GameTableModel::ColCount - 1, tableHeader->visualIndex(GameTableModel::ColName) + 1);
    updateCollectionColumn();
    updateActions();
}

MainWindow::~MainWindow() = default;

void MainWindow::buildUi()
{
    QStyle* st = style();

    // --- Toolbar ---------------------------------------------------------
    auto* tb = addToolBar(QStringLiteral("Main"));
    tb->setObjectName(QStringLiteral("mainToolbar"));
    tb->setMovable(false);
    tb->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_rescanAction = tb->addAction(st->standardIcon(QStyle::SP_BrowserReload), QStringLiteral("Rescan library"), this, &MainWindow::scanLibrary);
    m_rescanAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_R));
    m_libraryAction = new QAction(st->standardIcon(QStyle::SP_DirOpenIcon), QStringLiteral("Library folders..."), this);
    connect(m_libraryAction, &QAction::triggered, this, &MainWindow::openLibrarySetup);
    tb->addSeparator();
    tb->addWidget(new QLabel(QStringLiteral(" Device: "), tb));
    m_deviceCombo = new QComboBox(tb);
    m_deviceCombo->setMinimumWidth(260);
    m_deviceCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    tb->addWidget(m_deviceCombo);
    connect(m_deviceCombo, &QComboBox::activated, this, [this](int index) {
        const QString serial = m_deviceCombo->itemData(index).toString();
        if (!serial.isEmpty())
            m_device->setCurrentSerial(serial);
    });
    m_devicesAction = tb->addAction(st->standardIcon(QStyle::SP_ComputerIcon), QStringLiteral("Connect..."), this, &MainWindow::openDeviceManager);
    m_devicesAction->setToolTip(QStringLiteral("Pair and connect devices over wireless debugging"));
    m_deviceFoldersAction = tb->addAction(st->standardIcon(QStyle::SP_DirIcon), QStringLiteral("Device folders..."), this, &MainWindow::editDeviceFolders);
    m_refreshDeviceAction = tb->addAction(st->standardIcon(QStyle::SP_BrowserReload), QStringLiteral("Refresh device"), this, [this]() {
        m_resetSelectionOnNextState = false;
        m_device->refreshState();
    });
    m_refreshDeviceAction->setShortcut(QKeySequence(Qt::Key_F5));
    auto* spacer = new QWidget(tb);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    tb->addWidget(spacer);
    m_settingsAction = tb->addAction(st->standardIcon(QStyle::SP_FileDialogDetailedView), QStringLiteral("Settings"), this, &MainWindow::openSettings);
    m_syncAction = tb->addAction(st->standardIcon(QStyle::SP_MediaPlay), QStringLiteral("Sync to device"), this, &MainWindow::startSync);
    m_syncAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_S));
    if (QWidget* w = tb->widgetForAction(m_syncAction))
    {
        w->setObjectName(QStringLiteral("syncButton"));
        w->setStyleSheet(QStringLiteral("QToolButton#syncButton { font-weight: bold; padding: 4px 12px; }"));
    }

    // --- Library tab -----------------------------------------------------
    m_model = new GameTableModel(this);
    m_proxy = new GameFilterProxy(this);
    m_proxy->setGameModel(m_model);
    connect(m_model, &GameTableModel::checkStatesChanged, this, &MainWindow::scheduleSummary);

    m_sidebar = new SidebarTree(this);
    m_sidebar->setGameModel(m_model);
    connect(m_sidebar, &SidebarTree::filterChanged, this, &MainWindow::updateFilter);
    m_sidebar->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_sidebar, &QWidget::customContextMenuRequested, this, &MainWindow::showSidebarMenu);
    connect(m_sidebar, &SidebarTree::systemCheckRequested, this, [this](const QString& system, bool checked) {
        QVector<int> rows;
        for (int r = 0; r < m_model->rowCount(); ++r)
        {
            if (m_model->system(r) == system && (m_showHidden->isChecked() || !m_model->isHidden(r)))
                rows << r;
        }
        setChecked(rows, checked);
    });
    connect(m_model, &GameTableModel::collectionsChanged, this, [this]() {
        m_sidebar->updateCollections();
        updateCollectionColumn();
        updateDetails();
        scheduleSummary();
    });
    connect(m_sidebar, &SidebarTree::collectionCheckRequested, this, [this](const QString& name, bool checked) {
        QVector<int> rows;
        for (const QString& key : m_model->collections().value(name))
        {
            const int r = m_model->rowForKey(key);
            if (r >= 0)
                rows << r;
        }
        setChecked(rows, checked);
    });

    auto* center = new QWidget(this);
    auto* centerLayout = new QVBoxLayout(center);
    centerLayout->setContentsMargins(0, 0, 0, 0);
    auto* filterRow = new QHBoxLayout;
    m_search = new QLineEdit(center);
    m_search->setPlaceholderText(QStringLiteral("Search name, file, developer, genre..."));
    m_search->setClearButtonEnabled(true);
    m_statusFilter = new QComboBox(center);
    m_statusFilter->addItem(QStringLiteral("All games"), GameFilterProxy::AllGames);
    m_statusFilter->addItem(QStringLiteral("On device"), GameFilterProxy::OnDevice);
    m_statusFilter->addItem(QStringLiteral("Not on device"), GameFilterProxy::NotOnDevice);
    m_statusFilter->addItem(QStringLiteral("Pending changes"), GameFilterProxy::PendingChanges);
    m_statusFilter->addItem(QStringLiteral("Ticked"), GameFilterProxy::Checked);
    m_statusFilter->addItem(QStringLiteral("Media missing on device"), GameFilterProxy::MissingMedia);
    m_statusFilter->addItem(QStringLiteral("Only on device"), GameFilterProxy::DeviceOnly);
    m_showHidden = new QCheckBox(QStringLiteral("Show hidden"), center);
    m_showHidden->setChecked(true);
    m_showHidden->setToolTip(QStringLiteral("Show games marked as hidden in ES-DE"));
    auto* checkVisible = new QPushButton(QStringLiteral("Tick all shown"), center);
    auto* uncheckVisible = new QPushButton(QStringLiteral("Untick all shown"), center);
    auto* revert = new QPushButton(QStringLiteral("Revert"), center);
    revert->setToolTip(QStringLiteral("Discard pending changes: tick exactly what is on the device and undo collection edits"));
    filterRow->addWidget(m_search, 1);
    filterRow->addWidget(m_statusFilter);
    filterRow->addWidget(m_showHidden);
    filterRow->addSpacing(12);
    filterRow->addWidget(checkVisible);
    filterRow->addWidget(uncheckVisible);
    filterRow->addWidget(revert);
    centerLayout->addLayout(filterRow);
    connect(m_search, &QLineEdit::textChanged, m_proxy, &GameFilterProxy::setText);
    connect(m_statusFilter, &QComboBox::currentIndexChanged, this, [this]() {
        m_proxy->setStatusFilter(static_cast<GameFilterProxy::StatusFilter>(m_statusFilter->currentData().toInt()));
        scheduleSummary();
    });
    connect(m_showHidden, &QCheckBox::toggled, m_proxy, &GameFilterProxy::setShowHidden);

    m_table = new QTableView(center);
    m_table->setModel(m_proxy);
    m_table->setSortingEnabled(true);
    m_table->sortByColumn(GameTableModel::ColName, Qt::AscendingOrder);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->setWordWrap(false);
    m_table->setShowGrid(false);
    m_table->verticalHeader()->hide();
    m_table->verticalHeader()->setDefaultSectionSize(m_table->fontMetrics().height() + 8);
    m_table->horizontalHeader()->setHighlightSections(false);
    m_table->horizontalHeader()->setSectionsMovable(true);
    m_table->horizontalHeader()->setContextMenuPolicy(Qt::CustomContextMenu);
    m_table->setColumnWidth(GameTableModel::ColName, 380);
    m_table->setColumnWidth(GameTableModel::ColSystem, 110);
    m_table->setColumnWidth(GameTableModel::ColStatus, 190);
    m_table->setColumnWidth(GameTableModel::ColAction, 90);
    m_table->setColumnWidth(GameTableModel::ColSize, 80);
    m_table->setColumnWidth(GameTableModel::ColGenre, 140);
    m_table->setColumnWidth(GameTableModel::ColYear, 50);
    m_table->hideColumn(GameTableModel::ColDeveloper);
    m_table->hideColumn(GameTableModel::ColPlayers);
    m_table->hideColumn(GameTableModel::ColPath);
    m_table->setColumnWidth(GameTableModel::ColCollection, 70);
    m_table->hideColumn(GameTableModel::ColCollection);
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
    m_table->installEventFilter(this);
    connect(m_table, &QTableView::customContextMenuRequested, this, &MainWindow::showTableMenu);
    connect(m_table->horizontalHeader(), &QHeaderView::customContextMenuRequested, this, &MainWindow::showHeaderMenu);
    connect(m_table->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &MainWindow::updateDetails);
    connect(m_proxy, &QAbstractItemModel::modelReset, this, &MainWindow::updateDetails);
    centerLayout->addWidget(m_table, 1);

    m_emptyHint = new QLabel(center);
    m_emptyHint->setWordWrap(true);
    m_emptyHint->setAlignment(Qt::AlignCenter);
    m_emptyHint->hide();
    centerLayout->addWidget(m_emptyHint);

    m_details = new GameDetailsPanel(this);
    connect(m_details, &GameDetailsPanel::compareMediaRequested, this, &MainWindow::compareMedia);

    auto* splitter = new QSplitter(Qt::Horizontal, this);
    splitter->addWidget(m_sidebar);
    splitter->addWidget(center);
    splitter->addWidget(m_details);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setStretchFactor(2, 0);
    splitter->setSizes({270, 800, 330});
    splitter->setObjectName(QStringLiteral("librarySplitter"));
    const QByteArray splitterState = AppSettings::windowState(QStringLiteral("splitter"));
    if (!splitterState.isEmpty())
        splitter->restoreState(splitterState);
    connect(splitter, &QSplitter::splitterMoved, this,
            [splitter]() { AppSettings::setWindowState(QStringLiteral("splitter"), splitter->saveState()); });

    m_files = new FileManagerWidget(m_device, this);
    m_apps = new AppsWidget(m_device, this);

    m_tabs = new QTabWidget(this);
    m_tabs->setDocumentMode(true);
    m_tabs->addTab(splitter, QStringLiteral("ROM library"));
    m_tabs->addTab(m_files, QStringLiteral("Device files"));
    m_tabs->addTab(m_apps, QStringLiteral("Apps"));
    setCentralWidget(m_tabs);

    // --- Status bar -------------------------------------------------------
    m_statusText = new QLabel(this);
    m_busy = new QProgressBar(this);
    m_busy->setRange(0, 0);
    m_busy->setMaximumWidth(120);
    m_busy->setMaximumHeight(14);
    m_busy->hide();
    m_pendingText = new QLabel(this);
    m_deviceText = new QLabel(this);
    statusBar()->addWidget(m_busy);
    statusBar()->addWidget(m_statusText, 1);
    statusBar()->addPermanentWidget(m_pendingText);
    statusBar()->addPermanentWidget(m_deviceText);

    // Selection actions (menu + context menu)
    m_checkSelectedAction = new QAction(QStringLiteral("Tick selected"), this);
    connect(m_checkSelectedAction, &QAction::triggered, this, [this]() { setChecked(selectedSourceRows(), true); });
    m_uncheckSelectedAction = new QAction(QStringLiteral("Untick selected"), this);
    connect(m_uncheckSelectedAction, &QAction::triggered, this, [this]() { setChecked(selectedSourceRows(), false); });
    m_checkVisibleAction = new QAction(QStringLiteral("Tick all shown"), this);
    connect(m_checkVisibleAction, &QAction::triggered, this, [this]() { setChecked(m_proxy->sourceRowsInView(), true); });
    m_uncheckVisibleAction = new QAction(QStringLiteral("Untick all shown"), this);
    connect(m_uncheckVisibleAction, &QAction::triggered, this, [this]() { setChecked(m_proxy->sourceRowsInView(), false); });
    m_revertAction = new QAction(QStringLiteral("Revert to device contents"), this);
    connect(m_revertAction, &QAction::triggered, m_model, &GameTableModel::revertToDevice);
    connect(checkVisible, &QPushButton::clicked, m_checkVisibleAction, &QAction::trigger);
    connect(uncheckVisible, &QPushButton::clicked, m_uncheckVisibleAction, &QAction::trigger);
    connect(revert, &QPushButton::clicked, m_revertAction, &QAction::trigger);
}

void MainWindow::buildMenus()
{
    QMenu* file = menuBar()->addMenu(QStringLiteral("&Library"));
    file->addAction(m_libraryAction);
    file->addAction(m_rescanAction);
    file->addSeparator();
    file->addAction(m_settingsAction);
    file->addSeparator();
    QAction* quit = file->addAction(QStringLiteral("Quit"), this, &QWidget::close);
    quit->setShortcut(QKeySequence::Quit);

    QMenu* device = menuBar()->addMenu(QStringLiteral("&Device"));
    device->addAction(m_devicesAction);
    device->addAction(m_deviceFoldersAction);
    device->addAction(m_refreshDeviceAction);
    device->addSeparator();
    device->addAction(m_syncAction);

    QMenu* selection = menuBar()->addMenu(QStringLiteral("&Selection"));
    selection->addAction(m_checkSelectedAction);
    selection->addAction(m_uncheckSelectedAction);
    selection->addSeparator();
    selection->addAction(m_checkVisibleAction);
    selection->addAction(m_uncheckVisibleAction);
    selection->addSeparator();
    selection->addAction(m_revertAction);

    QMenu* help = menuBar()->addMenu(QStringLiteral("&Help"));
    help->addAction(QStringLiteral("About"), this, &MainWindow::showAbout);
}

void MainWindow::startup()
{
    const bool configured = !AppSettings::romDir().isEmpty() && QFileInfo(AppSettings::romDir()).isDir() &&
                            !AppSettings::esdeDir().isEmpty() && QFileInfo(AppSettings::esdeDir()).isDir();
    if (!configured)
    {
        LibrarySetupDialog dlg(this);
        dlg.exec();
    }
    scanLibrary();
    m_device->start();
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    AppSettings::setWindowState(QStringLiteral("geometry"), saveGeometry());
    AppSettings::setWindowState(QStringLiteral("tableHeader"), m_table->horizontalHeader()->saveState());
    const GameTableModel::Summary pending = m_model->summary();
    if (m_model->hasDevice() && (pending.copy + pending.remove + pending.update > 0 || !m_model->editedCollections().isEmpty()))
    {
        if (QMessageBox::question(this, windowTitle(), QStringLiteral("You have changes that were not synced to the device. Quit anyway?")) !=
            QMessageBox::Yes)
        {
            event->ignore();
            return;
        }
    }
    event->accept();
}

// ----------------------------------------------------------------------------
// Library
// ----------------------------------------------------------------------------

void MainWindow::scanLibrary()
{
    if (m_scanningLibrary)
        return;
    LibraryScanOptions options;
    options.romDir = AppSettings::romDir();
    options.esdeDir = AppSettings::esdeDir();
    options.mediaDir = AppSettings::mediaDirOverride();
    options.ignoredExtensions = AppSettings::ignoredExtensions();
    options.excludedSystems = AppSettings::excludedSystems();
    if (options.romDir.isEmpty() || !QFileInfo(options.romDir).isDir())
    {
        m_emptyHint->setText(QStringLiteral("No ROM folder configured. Use <b>Library › Library folders...</b> to choose one."));
        m_emptyHint->show();
        return;
    }
    m_scanningLibrary = true;
    m_busy->show();
    m_statusText->setText(QStringLiteral("Scanning library..."));
    updateActions();

    auto* watcher = new QFutureWatcher<std::shared_ptr<Library>>(this);
    connect(watcher, &QFutureWatcher<std::shared_ptr<Library>>::finished, this, [this, watcher]() {
        std::shared_ptr<Library> lib = watcher->result();
        watcher->deleteLater();
        m_scanningLibrary = false;
        m_busy->setVisible(m_device->isScanning());
        if (!lib)
        {
            m_statusText->setText(QStringLiteral("Library scan failed."));
            updateActions();
            return;
        }
        m_library = lib;
        m_model->setLibrary(m_library);
        m_sidebar->rebuild();
        m_resetSelectionOnNextState = false;
        applyDeviceStateToModel();
        qint64 total = 0;
        for (const SystemInfo& s : lib->systems)
            total += s.totalSize;
        m_statusText->setText(QStringLiteral("Library: %1 in %2 (%3)").arg(Format::count(lib->games.size(), QStringLiteral("game")), Format::count(lib->systems.size(), QStringLiteral("system"))).arg(Format::size(total)));
        m_emptyHint->setVisible(lib->games.isEmpty());
        m_emptyHint->setText(QStringLiteral("No games found in %1.").arg(QDir::toNativeSeparators(lib->romDir)));
        updateActions();
    });
    QPointer<MainWindow> self(this);
    watcher->setFuture(QtConcurrent::run([options, self]() {
        return LibraryScanner::scan(options, [self](const QString& status, int done, int total) {
            QMetaObject::invokeMethod(qApp, [self, status, done, total]() {
                if (self)
                    self->m_statusText->setText(QStringLiteral("%1 (%2/%3)").arg(status).arg(done + 1).arg(total));
            }, Qt::QueuedConnection);
        });
    }));
}

void MainWindow::openLibrarySetup()
{
    LibrarySetupDialog dlg(this);
    if (dlg.exec() == QDialog::Accepted)
        scanLibrary();
}

void MainWindow::openSettings()
{
    const SyncOptions before = AppSettings::syncOptions();
    const QStringList ignoredBefore = AppSettings::ignoredExtensions();
    const QStringList excludedBefore = AppSettings::excludedSystems();
    const QString adbBefore = AppSettings::adbPath();
    SettingsDialog dlg(this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    const SyncOptions after = AppSettings::syncOptions();
    if (after.mediaTypes != before.mediaTypes)
        m_model->setMediaTypes(after.mediaTypes);
    if (AppSettings::adbPath() != adbBefore)
        m_device->setAdbPath(AppSettings::adbPath());
    if (AppSettings::ignoredExtensions() != ignoredBefore || AppSettings::excludedSystems() != excludedBefore)
        scanLibrary();
}

// ----------------------------------------------------------------------------
// Device
// ----------------------------------------------------------------------------

void MainWindow::onDevicesChanged()
{
    const QVector<AdbDevice>& devices = m_device->devices();
    if (!m_preferredDevice.isEmpty())
    {
        for (const AdbDevice& d : devices)
        {
            if (d.serial == m_preferredDevice && d.isOnline())
            {
                m_preferredDevice.clear();
                m_device->setCurrentSerial(d.serial); // re-enters onDevicesChanged
                return;
            }
        }
    }
    m_deviceCombo->clear();
    auto* model = qobject_cast<QStandardItemModel*>(m_deviceCombo->model());
    int current = -1;
    for (const AdbDevice& d : devices)
    {
        QString label = d.displayName();
        if (!d.isOnline())
            label += QStringLiteral(" — %1").arg(d.state);
        m_deviceCombo->addItem(style()->standardIcon(d.isNetwork() ? QStyle::SP_DriveNetIcon : QStyle::SP_DriveHDIcon), label, d.serial);
        if (!d.isOnline() && model)
            model->item(m_deviceCombo->count() - 1)->setEnabled(false);
        if (d.serial == m_device->currentSerial())
            current = m_deviceCombo->count() - 1;
    }
    if (devices.isEmpty())
        m_deviceCombo->addItem(m_device->isServerRunning() ? QStringLiteral("No device — click Connect...")
                                                           : QStringLiteral("adb not running"),
                               QString());
    if (current < 0 && !devices.isEmpty())
    {
        m_deviceCombo->insertItem(0, QStringLiteral("Select a device..."), QString());
        current = 0;
    }
    m_deviceCombo->setCurrentIndex(qMax(0, current));
    updateActions();
}

void MainWindow::onCurrentDeviceChanged()
{
    onDevicesChanged();
    scheduleSummary();
}

void MainWindow::onProfileNeeded()
{
    editDeviceFolders();
}

void MainWindow::editDeviceFolders()
{
    if (m_device->currentSerial().isEmpty())
    {
        QMessageBox::information(this, windowTitle(), QStringLiteral("Connect a device first."));
        return;
    }
    if (m_device->profile().id.isEmpty())
        return; // still resolving the device id
    DevicePathsDialog dlg(m_device->currentSerial(), m_device->profile(), this);
    if (dlg.exec() == QDialog::Accepted)
    {
        m_resetSelectionOnNextState = true;
        m_device->setProfile(dlg.profile());
    }
}

void MainWindow::openDeviceManager()
{
    DeviceManagerDialog dlg(m_device, this);
    dlg.exec();
}

void MainWindow::applyDeviceStateToModel()
{
    if (!m_library)
        return;
    const DeviceState& state = m_device->state();
    if (!state.valid)
    {
        if (m_model->hasDevice())
            m_model->clearDevice();
        m_sidebar->updateCounts();
        scheduleSummary();
        updateActions();
        return;
    }

    // Keep the user's pending changes (ticks that differ from what is on the
    // device) across a manual refresh.
    QHash<QString, bool> overrides;
    if (!m_resetSelectionOnNextState && m_model->hasDevice())
    {
        for (int r = 0; r < m_model->rowCount(); ++r)
        {
            const bool deviceDefault = m_model->isDeviceOnly(r) || m_model->presence(r) != Presence::Absent;
            if (m_model->isChecked(r) != deviceDefault)
                overrides.insert(m_model->key(r), m_model->isChecked(r));
        }
    }
    const SyncOptions opts = AppSettings::syncOptions();
    m_model->setDeviceState(state, opts.mediaTypes, toSet(AppSettings::ignoredExtensions()));
    if (!overrides.isEmpty())
    {
        QVector<int> check, uncheck;
        for (int r = 0; r < m_model->rowCount(); ++r)
        {
            const auto it = overrides.constFind(m_model->key(r));
            if (it != overrides.constEnd() && it.value() != m_model->isChecked(r))
                (it.value() ? check : uncheck) << r;
        }
        m_model->setChecked(check, true);
        m_model->setChecked(uncheck, false);
    }
    m_resetSelectionOnNextState = false;
    m_sidebar->updateCounts();
    updateFilter(); // the merged collections may have new games
    updateCollectionColumn();
    scheduleSummary();
    updateActions();
}

void MainWindow::startSync()
{
    runSync(nullptr);
}

void MainWindow::startScopedSync(const QSet<QString>& keys)
{
    if (!keys.isEmpty())
        runSync(&keys);
}

void MainWindow::runSync(const QSet<QString>* scope, const QString& onlyCollection)
{
    if (!m_library || !m_model->hasDevice() || m_device->isScanning())
        return;
    SyncOptions opts = AppSettings::syncOptions();
    QMap<QString, QStringList> collections;
    if (!onlyCollection.isEmpty())
    {
        collections.insert(onlyCollection, m_model->collections().value(onlyCollection));
        opts.syncCollections = true;
    }
    else if (opts.syncCollections)
    {
        collections = m_model->collections();
    }
    const SyncPlan plan = SyncPlanner::plan(*m_library, m_device->state(), m_device->profile(), m_model->checkedDesktopKeys(),
                                            m_model->deviceOnlyItems(), m_model->checkedDeviceOnlyKeys(), opts, scope);
    SyncPreviewDialog preview(plan, *m_library, m_device->state(), opts, collections.keys(), m_model->editedCollections(), this);
    if (!onlyCollection.isEmpty())
        preview.setWindowTitle(QStringLiteral("Sync preview (custom collection “%1” only)").arg(onlyCollection));
    else if (scope)
        preview.setWindowTitle(QStringLiteral("Sync preview (%1 only)").arg(Format::count(scope->size(), QStringLiteral("game"))));
    if (preview.exec() != QDialog::Accepted)
        return;
    auto* job = new SyncJob(m_device->currentSerial(), m_library, m_device->profile(), plan, opts, collections);
    const bool ok = TransferProgressDialog::run(this, job, QStringLiteral("Syncing to %1").arg(m_device->profile().name.isEmpty() ? m_device->currentSerial() : m_device->profile().name));
    reloadDesktopCollections();
    // The written collections now hold the edits on both sides. After a failure they stay as pending edits, which
    // are harmless to apply again.
    if (ok)
        m_model->clearCollectionEdits(collections.keys());
    // A full sync resets every tick to the new device state; a scoped one keeps
    // the pending changes of the games it did not touch.
    m_resetSelectionOnNextState = scope == nullptr;
    m_device->refreshState();
}

void MainWindow::reloadDesktopCollections()
{
    if (!m_library || m_library->esdeDir.isEmpty())
        return;
    const QMap<QString, QStringList> loaded = Collections::loadFolder(m_library->esdeDir + QStringLiteral("/collections"), m_library->romDir);
    if (loaded == m_library->collections)
        return;
    auto lib = std::make_shared<Library>(*m_library);
    LibraryScanner::setCollections(lib.get(), loaded);
    m_library = lib;
    m_model->replaceLibrary(m_library);
}

void MainWindow::updateCollectionColumn()
{
    const QString name = m_model->currentCollection();
    // Only while a collection is selected in the sidebar (not for systems or All games), and only with a device.
    m_table->setColumnHidden(GameTableModel::ColCollection, !m_model->hasDevice() || name.isEmpty());
}

void MainWindow::setInCurrentCollection(const QVector<int>& sourceRows, bool in)
{
    if (m_model->hasDevice())
        m_model->setInCurrentCollection(sourceRows, in);
}

// ----------------------------------------------------------------------------
// Selection, filtering, summary
// ----------------------------------------------------------------------------

void MainWindow::setChecked(const QVector<int>& sourceRows, bool checked)
{
    if (!m_model->hasDevice())
    {
        m_statusText->setText(QStringLiteral("Connect a device and choose its folders to select games for it."));
        return;
    }
    m_model->setChecked(sourceRows, checked);
}

QVector<int> MainWindow::selectedSourceRows() const
{
    QVector<int> rows;
    for (const QModelIndex& idx : m_table->selectionModel()->selectedRows())
        rows << m_proxy->mapToSource(idx).row();
    return rows;
}

void MainWindow::toggleSelected()
{
    const QVector<int> rows = selectedSourceRows();
    if (rows.isEmpty())
        return;
    bool anyUnchecked = false;
    for (int r : rows)
        anyUnchecked |= !m_model->isChecked(r);
    setChecked(rows, anyUnchecked);
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_table && event->type() == QEvent::KeyPress)
    {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Space && ke->modifiers() == Qt::NoModifier)
        {
            toggleSelected();
            return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::updateFilter()
{
    m_proxy->setSystems(m_sidebar->selectedSystems());
    // The Include column edits the collection selected in the sidebar; with a system or All games selected there is none.
    const QString collection = m_sidebar->selectedCollection();
    m_model->setCurrentCollection(collection);
    // A snapshot: games unticked in the Include column stay in view until the filter changes.
    m_proxy->setCollection(collection, collection.isEmpty() ? QSet<QString>() : toSet(m_model->collections().value(collection)));
    updateCollectionColumn();
}

void MainWindow::scheduleSummary()
{
    m_summaryTimer.start();
}

void MainWindow::updateSummary()
{
    m_sidebar->updateCounts();
    const bool hasDevice = m_model->hasDevice();
    const DeviceState& state = m_device->state();

    if (m_device->currentSerial().isEmpty())
        m_deviceText->setText(QStringLiteral("No device"));
    else if (m_device->isScanning())
        m_deviceText->setText(QStringLiteral("%1 · reading...").arg(m_device->profile().name));
    else if (state.valid && state.freeBytes >= 0)
        m_deviceText->setText(QStringLiteral("%1 · %2 free of %3").arg(m_device->profile().name, Format::size(state.freeBytes), Format::size(state.totalBytes)));
    else
        m_deviceText->setText(m_device->profile().name);
    m_busy->setVisible(m_scanningLibrary || m_device->isScanning());

    if (!hasDevice)
    {
        m_pendingText->clear();
        return;
    }
    const GameTableModel::Summary s = m_model->summary();
    QStringList parts;
    parts << QStringLiteral("%1 ticked (%2)").arg(s.checked).arg(Format::size(s.checkedBytes));
    if (s.copy)
        parts << QStringLiteral("<span style='color:#2e9d4f'>+%1 copy (%2)</span>").arg(s.copy).arg(Format::size(s.copyBytes));
    if (s.update)
        parts << QStringLiteral("<span style='color:#2f7fd8'>~%1 update</span>").arg(s.update);
    if (s.remove)
        parts << QStringLiteral("<span style='color:#d83b3b'>−%1 delete (%2)</span>").arg(s.remove).arg(Format::size(s.removeBytes));
    const QStringList edited = m_model->editedCollections();
    if (!edited.isEmpty())
        parts << QStringLiteral("<span style='color:#2f7fd8'>%1 changed</span>").arg(Format::count(edited.size(), QStringLiteral("collection")));
    if (state.freeBytes >= 0 && s.copyBytes - s.removeBytes > state.freeBytes)
        parts << QStringLiteral("<span style='color:#d83b3b'><b>not enough space</b></span>");
    m_pendingText->setText(parts.join(QStringLiteral(" · ")));
    updateActions();
}

void MainWindow::compareMedia(int sourceRow, int mediaIndex)
{
    const auto lib = m_model->library();
    const Game* g = m_model->game(sourceRow);
    if (!lib || !g || mediaIndex < 0 || mediaIndex >= g->media.size())
        return;
    const MediaFile& m = g->media[mediaIndex];
    MediaCompareRequest request;
    request.title = QStringLiteral("%1 · %2").arg(g->name, m.type);
    request.localPath = lib->localMediaPath(*g, m);
    if (m_model->hasDevice())
    {
        request.serial = m_device->currentSerial();
        const DeviceState& state = m_model->deviceState();
        const QString key = DeviceStatus::deviceMediaKey(*g, m, state);
        const QString mediaDir = m_device->profile().effectiveMediaDir() + QLatin1Char('/');
        if (!key.isEmpty())
        {
            request.remotePath = mediaDir + key;
            request.remoteSize = state.mediaFiles.value(key);
            request.deviceKey = key;
        }
        request.targetKey = DeviceStatus::mediaKey(*g, m);
        request.targetRemotePath = mediaDir + request.targetKey;
    }
    if (!m_previewCache)
        m_previewCache = std::make_unique<MediaPreviewCache>();
    auto* dialog = new MediaCompareDialog(request, m_previewCache.get(), this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    const QString gameKey = g->key;
    connect(dialog, &MediaCompareDialog::deviceMediaReplaced, this, [this, gameKey](const QString& oldKey, const QString& newKey, qint64 size) {
        m_device->setMediaFile(oldKey, newKey, size);
        selectGame(gameKey); // the model reset cleared the selection
    });
    connect(dialog, &MediaCompareDialog::desktopMediaReplaced, this, [this, gameKey, mediaIndex](const QString& path, qint64 size) {
        replaceDesktopMedia(gameKey, mediaIndex, path, size);
    });
    dialog->open(); // window-modal: one comparison at a time
}

void MainWindow::replaceDesktopMedia(const QString& gameKey, int mediaIndex, const QString& newLocalPath, qint64 size)
{
    if (!m_library)
        return;
    const Game* g = m_library->game(gameKey);
    if (!g || mediaIndex < 0 || mediaIndex >= g->media.size())
        return;
    const MediaFile& m = g->media[mediaIndex];
    const QString typeDir = m_library->mediaDir + QLatin1Char('/') + g->system + QLatin1Char('/') + m.type + QLatin1Char('/');
    if (!newLocalPath.startsWith(typeDir))
        return;
    auto lib = std::make_shared<Library>(*m_library);
    if (!LibraryScanner::replaceMedia(lib.get(), gameKey, mediaIndex, newLocalPath.mid(typeDir.size()), size))
        return;

    // A new library resets the model: keep the ticks.
    const QSet<QString> checked = m_model->checkedDesktopKeys() + m_model->checkedDeviceOnlyKeys();
    const bool hadDevice = m_model->hasDevice();
    m_library = lib;
    m_model->setLibrary(m_library);
    applyDeviceStateToModel();
    if (hadDevice && m_model->hasDevice())
    {
        QVector<int> check, uncheck;
        for (int r = 0; r < m_model->rowCount(); ++r)
        {
            const bool want = checked.contains(m_model->key(r));
            if (want != m_model->isChecked(r))
                (want ? check : uncheck) << r;
        }
        m_model->setChecked(check, true);
        m_model->setChecked(uncheck, false);
    }
    selectGame(gameKey);
}

void MainWindow::selectGame(const QString& key)
{
    const int row = m_model->rowForKey(key);
    if (row < 0)
        return;
    const QModelIndex index = m_proxy->mapFromSource(m_model->index(row, 0));
    if (!index.isValid())
        return;
    m_table->selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    m_table->scrollTo(index);
    updateDetails();
}

void MainWindow::updateDetails()
{
    const QModelIndex current = m_table->selectionModel()->currentIndex();
    if (!current.isValid())
    {
        m_details->clear();
        return;
    }
    m_details->showRow(m_model, m_proxy->mapToSource(current).row());
}

void MainWindow::updateActions()
{
    const bool device = !m_device->currentSerial().isEmpty();
    const bool ready = m_library && m_model->hasDevice() && !m_device->isScanning() && !m_scanningLibrary;
    m_rescanAction->setEnabled(!m_scanningLibrary);
    m_deviceFoldersAction->setEnabled(device);
    m_refreshDeviceAction->setEnabled(device && m_device->profile().isConfigured() && !m_device->isScanning());
    m_syncAction->setEnabled(ready);
    for (QAction* a : {m_checkSelectedAction, m_uncheckSelectedAction, m_checkVisibleAction, m_uncheckVisibleAction, m_revertAction})
        a->setEnabled(m_model->hasDevice());
    if (!device)
        m_syncAction->setToolTip(QStringLiteral("Connect a device first"));
    else if (!m_device->profile().isConfigured())
        m_syncAction->setToolTip(QStringLiteral("Set the device folders first"));
    else
        m_syncAction->setToolTip(QStringLiteral("Copy ticked games to the device and delete unticked ones"));
}

void MainWindow::showSidebarMenu(const QPoint& pos)
{
    const QString collection = m_sidebar->collectionAt(pos);
    if (!collection.isEmpty())
    {
        showCollectionMenu(collection, pos);
        return;
    }
    const QString system = m_sidebar->systemAt(pos);
    if (system.isEmpty())
        return;
    // Every game of the system with a pending change, hidden ones included: the scoped sync follows their ticks.
    QSet<QString> keys;
    for (int r = 0; r < m_model->rowCount(); ++r)
    {
        if (m_model->system(r) == system && m_model->pending(r) != GameTableModel::Pending::None)
            keys.insert(m_model->key(r));
    }
    QString text = QStringLiteral("Sync this system only");
    if (m_model->hasDevice())
        text += keys.isEmpty() ? QStringLiteral(" (no pending changes)")
                               : QStringLiteral(" (%1 with changes)").arg(Format::count(keys.size(), QStringLiteral("game")));
    QMenu menu(this);
    QAction* syncOnly = menu.addAction(style()->standardIcon(QStyle::SP_MediaPlay), text, this, [this, keys]() { startScopedSync(keys); });
    syncOnly->setEnabled(m_syncAction->isEnabled() && !keys.isEmpty());
    syncOnly->setToolTip(QStringLiteral("Copy, update or delete only this system's games according to their ticks; other systems are left as they are"));
    menu.setToolTipsVisible(true);
    menu.exec(m_sidebar->viewport()->mapToGlobal(pos));
}

void MainWindow::showCollectionMenu(const QString& name, const QPoint& pos)
{
    // Its games with a pending change (hidden ones included), plus the collection file itself.
    QSet<QString> keys;
    for (const QString& key : m_model->collections().value(name))
    {
        const int r = m_model->rowForKey(key);
        if (r >= 0 && m_model->pending(r) != GameTableModel::Pending::None)
            keys.insert(key);
    }
    QString text = QStringLiteral("Sync this collection only");
    if (m_model->hasDevice())
        text += keys.isEmpty() ? QStringLiteral(" (only the collection file)")
                               : QStringLiteral(" (%1 with changes)").arg(Format::count(keys.size(), QStringLiteral("game")));
    QMenu menu(this);
    QAction* syncOnly = menu.addAction(style()->standardIcon(QStyle::SP_MediaPlay), text, this,
                                       [this, keys, name]() { runSync(&keys, name); });
    syncOnly->setEnabled(m_syncAction->isEnabled());
    syncOnly->setToolTip(QStringLiteral("Copy, update or delete only this collection's games according to their ticks, and "
                                        "write the collection to the device and the computer; everything else is left as it is"));
    menu.setToolTipsVisible(true);
    menu.exec(m_sidebar->viewport()->mapToGlobal(pos));
}

void MainWindow::showTableMenu(const QPoint& pos)
{
    QMenu menu(this);
    menu.setToolTipsVisible(true);
    menu.addAction(m_checkSelectedAction);
    menu.addAction(m_uncheckSelectedAction);
    menu.addSeparator();
    menu.addAction(m_checkVisibleAction);
    menu.addAction(m_uncheckVisibleAction);
    menu.addSeparator();
    const QModelIndex idx = m_table->indexAt(pos);
    const int row = idx.isValid() ? m_proxy->mapToSource(idx).row() : -1;
    if (row >= 0)
    {
        // The clicked game, or the whole selection when the click is inside it.
        QVector<int> rows = selectedSourceRows();
        if (!rows.contains(row))
            rows = {row};
        QSet<QString> keys;
        for (int r : rows)
        {
            if (m_model->pending(r) != GameTableModel::Pending::None)
                keys.insert(m_model->key(r));
        }
        QString text = rows.size() == 1 ? QStringLiteral("Sync only this game")
                                        : QStringLiteral("Sync only the %1").arg(Format::count(rows.size(), QStringLiteral("selected game")));
        if (m_model->hasDevice() && keys.isEmpty())
            text += QStringLiteral(" (no pending changes)");
        else if (keys.size() < rows.size())
            text += QStringLiteral(" (%1 with changes)").arg(keys.size());
        QAction* syncOnly = menu.addAction(style()->standardIcon(QStyle::SP_MediaPlay), text, this, [this, keys]() { startScopedSync(keys); });
        syncOnly->setEnabled(m_syncAction->isEnabled() && !keys.isEmpty());
        syncOnly->setToolTip(QStringLiteral("Copy, update or delete only these games according to their ticks; other games are left as they are"));
        menu.addSeparator();
        const QString collection = m_model->currentCollection();
        if (m_model->hasDevice() && !collection.isEmpty())
        {
            bool anyIn = false, anyOut = false;
            for (int r : rows)
                (m_model->isInCollection(r, collection) ? anyIn : anyOut) = true;
            QAction* add = menu.addAction(QStringLiteral("Add to collection “%1”").arg(collection), this, [this, rows]() { setInCurrentCollection(rows, true); });
            add->setEnabled(anyOut);
            QAction* remove = menu.addAction(QStringLiteral("Remove from collection “%1”").arg(collection), this, [this, rows]() { setInCurrentCollection(rows, false); });
            remove->setEnabled(anyIn);
            menu.addSeparator();
        }
    }
    if (const Game* g = m_model->game(row))
    {
        const QString path = m_library->romDir + QLatin1Char('/') + g->system + QLatin1Char('/') + g->relPath;
        menu.addAction(QStringLiteral("Show in file browser"), this, [path]() {
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
        });
        menu.addAction(QStringLiteral("Copy name"), this, [name = g->name]() { QApplication::clipboard()->setText(name); });
        menu.addAction(QStringLiteral("Copy path"), this, [path]() { QApplication::clipboard()->setText(QDir::toNativeSeparators(path)); });
    }
    menu.exec(m_table->viewport()->mapToGlobal(pos));
}

void MainWindow::showHeaderMenu(const QPoint& pos)
{
    QMenu menu(this);
    for (int c = 0; c < GameTableModel::ColCount; ++c)
    {
        if (c == GameTableModel::ColName || c == GameTableModel::ColCollection) // the collection column follows the sidebar
            continue;
        QAction* a = menu.addAction(m_model->headerData(c, Qt::Horizontal, Qt::DisplayRole).toString());
        a->setCheckable(true);
        a->setChecked(!m_table->isColumnHidden(c));
        connect(a, &QAction::toggled, this, [this, c](bool on) { m_table->setColumnHidden(c, !on); });
    }
    menu.exec(m_table->horizontalHeader()->mapToGlobal(pos));
}

void MainWindow::showAbout()
{
    QMessageBox::about(this, QStringLiteral("About ESDE ROM Manager"),
                       QStringLiteral("<h3>ESDE ROM Manager %1</h3>"
                                      "<p>Sync your ES-DE ROM collection, metadata and media to Android handhelds over "
                                      "wireless debugging (adb).</p>"
                                      "<p>Built with Qt %2.</p>")
                           .arg(QStringLiteral(APP_VERSION), QString::fromLatin1(qVersion())));
}
