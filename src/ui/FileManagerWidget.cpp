#include "ui/FileManagerWidget.hpp"

#include "adb/AdbClient.hpp"
#include "app/AppSettings.hpp"
#include "sync/TransferJob.hpp"
#include "ui/DeviceController.hpp"
#include "ui/TransferProgressDialog.hpp"
#include "util/Format.hpp"
#include "util/ShellQuote.hpp"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDrag>
#include <QDateTime>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSortFilterProxyModel>
#include <QStandardItemModel>
#include <QStyle>
#include <QToolBar>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>
#include <QtConcurrent>

#include <algorithm>

namespace
{
constexpr int IsDirRole = Qt::UserRole;
constexpr int SortKeyRole = Qt::UserRole + 1;
constexpr int PathRole = Qt::UserRole + 2;  // full device path; empty for the "Loading..." placeholder
constexpr int StateRole = Qt::UserRole + 3; // FolderState, folders only

enum FolderState
{
    NotLoaded = 0,
    Loading,
    Loaded,
};

QString permissions(quint32 mode)
{
    QString s;
    s += (mode & 0170000) == 0040000 ? QLatin1Char('d') : ((mode & 0170000) == 0120000 ? QLatin1Char('l') : QLatin1Char('-'));
    const char* rwx = "rwxrwxrwx";
    for (int i = 0; i < 9; ++i)
        s += (mode & (0400 >> i)) ? QLatin1Char(rwx[i]) : QLatin1Char('-');
    return s;
}

QString parentPath(const QString& path)
{
    if (path == QLatin1String("/") || path.isEmpty())
        return QStringLiteral("/");
    const int slash = path.lastIndexOf(QLatin1Char('/'));
    return slash <= 0 ? QStringLiteral("/") : path.left(slash);
}

QString joinPath(const QString& dir, const QString& name)
{
    return (dir == QLatin1String("/") ? QString() : dir) + QLatin1Char('/') + name;
}

bool isUnder(const QString& path, const QString& dir)
{
    return path == dir || path.startsWith(dir == QLatin1String("/") ? dir : dir + QLatin1Char('/'));
}

QStandardItem* placeholder(const QString& text)
{
    auto* item = new QStandardItem(text);
    item->setFlags(Qt::NoItemFlags); // greyed out, not selectable
    item->setData(QString(), SortKeyRole);
    return item;
}

// Device paths dragged or copied in the file manager: the serial on the first line, then one path per line.
const QString kDevicePathsMime = QStringLiteral("application/x-esderommanager-device-paths");

QMimeData* devicePathsMime(const QString& serial, const QStringList& paths)
{
    auto* data = new QMimeData;
    data->setData(kDevicePathsMime, (QStringList{serial} + paths).join(QLatin1Char('\n')).toUtf8());
    return data;
}

// The paths, if they come from this device.
QStringList devicePaths(const QMimeData* data, const QString& serial)
{
    if (!data || serial.isEmpty() || !data->hasFormat(kDevicePathsMime))
        return {};
    QStringList lines = QString::fromUtf8(data->data(kDevicePathsMime)).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    if (lines.isEmpty() || lines.takeFirst() != serial)
        return {};
    return lines;
}

QStringList localFiles(const QMimeData* data)
{
    QStringList files;
    if (data && data->hasUrls())
    {
        for (const QUrl& url : data->urls())
        {
            if (url.isLocalFile())
                files << url.toLocalFile();
        }
    }
    return files;
}

// Drags start from our own data instead of the model's, so that the view never removes the rows after a move.
class DeviceTreeView : public QTreeView
{
public:
    using QTreeView::QTreeView;
    std::function<QMimeData*()> dragData;

protected:
    void startDrag(Qt::DropActions) override
    {
        QMimeData* mime = dragData ? dragData() : nullptr;
        if (!mime)
            return;
        auto* drag = new QDrag(this);
        drag->setMimeData(mime);
        drag->exec(Qt::MoveAction | Qt::CopyAction, Qt::MoveAction);
    }
};

struct Listing
{
    bool ok = false;
    QString error;
    QVector<RemoteEntry> entries;
};

template <typename Done>
void listAsync(QObject* context, const QString& serial, const QString& path, Done done)
{
    auto* watcher = new QFutureWatcher<Listing>(context);
    QObject::connect(watcher, &QFutureWatcher<Listing>::finished, context, [watcher, done]() {
        const Listing l = watcher->result();
        watcher->deleteLater();
        done(l);
    });
    watcher->setFuture(QtConcurrent::run([serial, path]() {
        Listing l;
        AdbSync sync(serial);
        l.ok = sync.list(path, &l.entries, &l.error);
        return l;
    }));
}
} // namespace

FileManagerWidget::FileManagerWidget(DeviceController* controller, QWidget* parent)
    : QWidget(parent)
    , m_controller(controller)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);

    auto* toolbar = new QToolBar(this);
    toolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    QStyle* st = style();
    m_backAction = toolbar->addAction(st->standardIcon(QStyle::SP_ArrowBack), QStringLiteral("Back"), this, &FileManagerWidget::goBack);
    m_upAction = toolbar->addAction(st->standardIcon(QStyle::SP_FileDialogToParent), QStringLiteral("Up"), this, &FileManagerWidget::goUp);
    m_refreshAction = toolbar->addAction(st->standardIcon(QStyle::SP_BrowserReload), QStringLiteral("Refresh"), this, &FileManagerWidget::refresh);
    m_refreshAction->setShortcut(QKeySequence::Refresh);
    m_places = new QToolButton(this);
    m_places->setText(QStringLiteral("Places"));
    m_places->setIcon(st->standardIcon(QStyle::SP_DriveHDIcon));
    m_places->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_places->setPopupMode(QToolButton::InstantPopup);
    m_places->setMenu(new QMenu(m_places));
    connect(m_places->menu(), &QMenu::aboutToShow, this, &FileManagerWidget::populateShortcuts);
    toolbar->addWidget(m_places);
    m_pathEdit = new QLineEdit(this);
    toolbar->addWidget(m_pathEdit);
    connect(m_pathEdit, &QLineEdit::returnPressed, this, [this]() { navigate(m_pathEdit->text().trimmed()); });

    auto* actions = new QToolBar(this);
    actions->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_uploadFilesAction = actions->addAction(st->standardIcon(QStyle::SP_ArrowUp), QStringLiteral("Upload files..."), this, &FileManagerWidget::uploadFiles);
    m_uploadFolderAction = actions->addAction(st->standardIcon(QStyle::SP_DirIcon), QStringLiteral("Upload folder..."), this, &FileManagerWidget::uploadFolder);
    m_downloadAction = actions->addAction(st->standardIcon(QStyle::SP_ArrowDown), QStringLiteral("Download..."), this, &FileManagerWidget::download);
    actions->addSeparator();
    m_newFolderAction = actions->addAction(st->standardIcon(QStyle::SP_FileDialogNewFolder), QStringLiteral("New folder"), this, &FileManagerWidget::newFolder);
    m_renameAction = actions->addAction(QStringLiteral("Rename"), this, &FileManagerWidget::renameSelected);
    m_renameAction->setShortcut(Qt::Key_F2);
    m_deleteAction = actions->addAction(st->standardIcon(QStyle::SP_TrashIcon), QStringLiteral("Delete"), this, &FileManagerWidget::deleteSelected);
    m_deleteAction->setShortcut(QKeySequence::Delete);
    m_copyAction = new QAction(QStringLiteral("Copy"), this);
    m_copyAction->setShortcut(QKeySequence::Copy);
    connect(m_copyAction, &QAction::triggered, this, &FileManagerWidget::copySelected);
    m_pasteAction = new QAction(QStringLiteral("Paste"), this);
    m_pasteAction->setShortcut(QKeySequence::Paste);
    m_pasteAction->setToolTip(QStringLiteral("Paste items copied here, or files copied on the computer"));
    connect(m_pasteAction, &QAction::triggered, this, &FileManagerWidget::paste);
    // The path field keeps its own copy and paste: line edits claim those keys first.
    for (QAction* a : {m_refreshAction, m_renameAction, m_deleteAction, m_copyAction, m_pasteAction})
        a->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    addActions({m_refreshAction, m_renameAction, m_deleteAction, m_copyAction, m_pasteAction});

    layout->addWidget(toolbar);
    layout->addWidget(actions);

    m_model = new QStandardItemModel(0, 4, this);
    m_model->setHorizontalHeaderLabels({QStringLiteral("Name"), QStringLiteral("Size"), QStringLiteral("Modified"), QStringLiteral("Permissions")});
    m_proxy = new QSortFilterProxyModel(this);
    m_proxy->setSourceModel(m_model);
    m_proxy->setSortRole(SortKeyRole);
    auto* view = new DeviceTreeView(this);
    view->dragData = [this]() {
        const QStringList paths = selectedRemotePaths();
        return paths.isEmpty() ? nullptr : devicePathsMime(m_serial, paths);
    };
    m_view = view;
    m_view->setModel(m_proxy);
    m_view->setUniformRowHeights(true);
    m_view->setSortingEnabled(true);
    m_view->sortByColumn(0, Qt::AscendingOrder);
    m_view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    // A Stretch column would absorb every drag of the other columns' edges, so the
    // edges move the wrong way; instead Name is sized to fill until the user resizes.
    QHeaderView* header = m_view->header();
    header->setSectionResizeMode(QHeaderView::Interactive);
    header->setStretchLastSection(false);
    header->setMinimumSectionSize(40);
    header->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(header, &QHeaderView::sectionResized, this, [this]() {
        if (!m_fittingColumns)
            m_userSizedColumns = true;
    });
    connect(header, &QHeaderView::customContextMenuRequested, this, [this, header](const QPoint& pos) {
        QMenu menu(this);
        menu.addAction(QStringLiteral("Reset column widths"), this, [this]() {
            m_userSizedColumns = false;
            fitColumns();
        });
        menu.exec(header->mapToGlobal(pos));
    });
    m_view->setContextMenuPolicy(Qt::CustomContextMenu);
    m_view->setDragEnabled(true);
    m_view->setAcceptDrops(true);
    m_view->viewport()->setAcceptDrops(true);
    m_view->setDropIndicatorShown(true);
    m_view->viewport()->installEventFilter(this);
    layout->addWidget(m_view, 1);

    m_status = new QLabel(this);
    layout->addWidget(m_status);

    // Folders are listed the first time they are expanded (arrow, double-click or the right arrow key).
    connect(m_view, &QTreeView::expanded, this, [this](const QModelIndex& idx) {
        QStandardItem* item = itemAt(idx);
        if (item && item->data(IsDirRole).toBool() && item->data(StateRole).toInt() == NotLoaded)
            loadFolder(item);
    });
    connect(m_view, &QTreeView::customContextMenuRequested, this, &FileManagerWidget::showContextMenu);
    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged, this, &FileManagerWidget::updateActions);
    connect(m_controller, &DeviceController::currentDeviceChanged, this, &FileManagerWidget::onDeviceChanged);

    onDeviceChanged();
}

void FileManagerWidget::onDeviceChanged()
{
    const QString serial = m_controller->currentSerial();
    if (serial == m_serial)
    {
        updateActions();
        return;
    }
    m_serial = serial;
    m_history.clear();
    m_path.clear();
    m_rootToken = ++m_nextToken; // drop listings still running for the previous device
    m_loadTokens.clear();
    m_pendingExpand.clear();
    m_model->removeRows(0, m_model->rowCount());
    if (m_serial.isEmpty())
    {
        m_pathEdit->clear();
        m_status->setText(QStringLiteral("No device connected."));
    }
    else
    {
        navigate(QStringLiteral("/storage/emulated/0"), false);
    }
    updateActions();
}

QStandardItem* FileManagerWidget::itemAt(const QModelIndex& proxyIndex) const
{
    if (!proxyIndex.isValid())
        return nullptr;
    return m_model->itemFromIndex(m_proxy->mapToSource(proxyIndex.siblingAtColumn(0)));
}

QStandardItem* FileManagerWidget::itemForPath(const QString& path) const
{
    QStandardItem* cur = m_model->invisibleRootItem();
    if (m_path.isEmpty() || !isUnder(path, m_path))
        return nullptr;
    if (path == m_path)
        return cur;
    const QString rest = path.mid(m_path == QLatin1String("/") ? 1 : m_path.size() + 1);
    QString curPath = m_path;
    for (const QString& part : rest.split(QLatin1Char('/'), Qt::SkipEmptyParts))
    {
        curPath = joinPath(curPath, part);
        QStandardItem* next = nullptr;
        for (int r = 0; r < cur->rowCount() && !next; ++r)
        {
            QStandardItem* child = cur->child(r, 0);
            if (child && child->data(PathRole).toString() == curPath)
                next = child;
        }
        if (!next)
            return nullptr;
        cur = next;
    }
    return cur;
}

void FileManagerWidget::navigate(const QString& pathIn, bool addToHistory)
{
    if (m_serial.isEmpty())
        return;
    QString path = pathIn.trimmed();
    path.replace(QLatin1Char('\\'), QLatin1Char('/'));
    while (path.size() > 1 && path.endsWith(QLatin1Char('/')))
        path.chop(1);
    if (path.isEmpty())
        path = QStringLiteral("/");
    if (addToHistory && !m_path.isEmpty() && m_path != path)
        m_history << m_path;
    if (path != m_path)
        m_pendingExpand.clear();
    loadRoot(path);
}

void FileManagerWidget::loadRoot(const QString& path)
{
    const int token = ++m_nextToken;
    m_rootToken = token;
    m_status->setText(QStringLiteral("Loading %1...").arg(path));
    m_pathEdit->setText(path);
    listAsync(this, m_serial, path, [this, token, path](const Listing& l) {
        if (token != m_rootToken)
            return;
        if (!l.ok)
        {
            m_status->setText(QStringLiteral("Cannot open %1: %2").arg(path, l.error));
            m_pathEdit->setText(m_path);
            return;
        }
        const bool samePath = path == m_path;
        const int scroll = m_view->verticalScrollBar()->value();
        m_path = path;
        m_pathEdit->setText(path);
        m_loadTokens.clear(); // every folder item is replaced
        populate(m_model->invisibleRootItem(), path, l.entries);
        fitColumns();
        if (samePath)
            m_view->verticalScrollBar()->setValue(scroll);

        int dirs = 0, files = 0;
        qint64 total = 0;
        for (const RemoteEntry& e : l.entries)
        {
            if (e.isDir() || e.isLink())
                ++dirs;
            else
            {
                ++files;
                total += static_cast<qint64>(e.size);
            }
        }
        m_status->setText(QStringLiteral("%1: %2, %3 (%4)")
                              .arg(path, Format::count(dirs, QStringLiteral("folder")), Format::count(files, QStringLiteral("file")))
                              .arg(Format::size(total)));
        updateActions();
    });
}

void FileManagerWidget::loadFolder(QStandardItem* item)
{
    const QString path = item->data(PathRole).toString();
    item->setData(Loading, StateRole);
    if (item->rowCount() == 1 && item->child(0)->data(PathRole).toString().isEmpty())
        item->child(0)->setText(QStringLiteral("Loading..."));
    const int token = ++m_nextToken;
    m_loadTokens.insert(path, token);
    listAsync(this, m_serial, path, [this, token, path](const Listing& l) {
        if (m_loadTokens.value(path) != token)
            return;
        m_loadTokens.remove(path);
        QStandardItem* it = itemForPath(path);
        if (!it || it == m_model->invisibleRootItem())
            return;
        if (!l.ok)
        {
            // Shown in place of the contents; collapsing and expanding again retries.
            it->setData(NotLoaded, StateRole);
            it->removeRows(0, it->rowCount());
            it->appendRow(placeholder(QStringLiteral("Cannot open: %1").arg(l.error)));
            m_pendingExpand.remove(path);
            return;
        }
        populate(it, path, l.entries);
        it->setData(Loaded, StateRole);
        if (m_pendingExpand.remove(path))
            m_view->expand(m_proxy->mapFromSource(it->index()));
        updateActions();
    });
}

void FileManagerWidget::populate(QStandardItem* parent, const QString& dir, const QVector<RemoteEntry>& entries)
{
    parent->removeRows(0, parent->rowCount());
    const QIcon dirIcon = style()->standardIcon(QStyle::SP_DirIcon);
    const QIcon linkIcon = style()->standardIcon(QStyle::SP_DirLinkIcon);
    const QIcon fileIcon = style()->standardIcon(QStyle::SP_FileIcon);
    QVector<QStandardItem*> reopen;
    for (const RemoteEntry& e : entries)
    {
        const bool isDir = e.isDir() || e.isLink();
        const QString path = joinPath(dir, e.name);
        auto* name = new QStandardItem(e.isDir() ? dirIcon : (e.isLink() ? linkIcon : fileIcon), e.name);
        name->setData(isDir, IsDirRole);
        name->setData(path, PathRole);
        name->setData(QString(isDir ? QLatin1Char('0') : QLatin1Char('1')) + e.name.toLower(), SortKeyRole);
        name->setToolTip(path);
        if (isDir)
        {
            name->setData(NotLoaded, StateRole);
            name->appendRow(placeholder(QStringLiteral("Loading..."))); // gives the folder its expand arrow
            if (m_pendingExpand.remove(path))
                reopen << name;
        }
        auto* size = new QStandardItem(isDir ? QString() : Format::size(static_cast<qint64>(e.size)));
        size->setData(isDir ? qint64(-1) : static_cast<qint64>(e.size), SortKeyRole);
        size->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        const QDateTime mtime = QDateTime::fromSecsSinceEpoch(e.mtime);
        auto* modified = new QStandardItem(QLocale().toString(mtime, QLocale::ShortFormat));
        modified->setData(e.mtime, SortKeyRole);
        auto* perms = new QStandardItem(permissions(e.mode));
        perms->setData(permissions(e.mode), SortKeyRole);
        parent->appendRow({name, size, modified, perms});
    }
    // Folders that were open before a refresh: expanding lists them again.
    for (QStandardItem* item : reopen)
        m_view->expand(m_proxy->mapFromSource(item->index()));
}

void FileManagerWidget::collectExpanded(QStandardItem* parent, QSet<QString>* out) const
{
    for (int r = 0; r < parent->rowCount(); ++r)
    {
        QStandardItem* child = parent->child(r, 0);
        if (!child || !child->data(IsDirRole).toBool() || !m_view->isExpanded(m_proxy->mapFromSource(child->index())))
            continue;
        out->insert(child->data(PathRole).toString());
        collectExpanded(child, out);
    }
}

void FileManagerWidget::reloadDir(const QString& path)
{
    if (m_serial.isEmpty())
        return;
    QStandardItem* item = itemForPath(path);
    if (!item)
        return; // not shown: it is listed when it is opened
    QSet<QString> expanded;
    collectExpanded(item, &expanded);
    if (item == m_model->invisibleRootItem())
    {
        m_pendingExpand.unite(expanded);
        loadRoot(m_path);
        return;
    }
    const bool isExpanded = m_view->isExpanded(m_proxy->mapFromSource(item->index()));
    if (item->data(StateRole).toInt() == NotLoaded && !isExpanded)
        return; // never listed, or failed while collapsed: listed on the next expand
    m_pendingExpand.unite(expanded);
    if (isExpanded)
        m_pendingExpand.insert(path);
    loadFolder(item);
}

void FileManagerWidget::revealDir(const QString& path)
{
    reloadDir(path);
    QStandardItem* item = itemForPath(path);
    if (item && item != m_model->invisibleRootItem())
        m_view->expand(m_proxy->mapFromSource(item->index())); // lists it if it never was
}

void FileManagerWidget::refresh()
{
    reloadDir(m_path);
}

void FileManagerWidget::goUp()
{
    // Keep the folder we come from, and what was open inside it, open in the new tree.
    QSet<QString> expanded{m_path};
    collectExpanded(m_model->invisibleRootItem(), &expanded);
    navigate(parentPath(m_path));
    m_pendingExpand = expanded;
}

void FileManagerWidget::goBack()
{
    if (m_history.isEmpty())
        return;
    navigate(m_history.takeLast(), false);
}

void FileManagerWidget::populateShortcuts()
{
    QMenu* menu = m_places->menu();
    menu->clear();
    if (m_serial.isEmpty())
        return;
    menu->addAction(QStringLiteral("Internal storage"), this, [this]() { navigate(QStringLiteral("/storage/emulated/0")); });
    menu->addAction(QStringLiteral("Download folder"), this, [this]() { navigate(QStringLiteral("/storage/emulated/0/Download")); });
    const DeviceProfile& p = m_controller->profile();
    if (p.isConfigured())
    {
        menu->addSeparator();
        menu->addAction(QStringLiteral("ROM folder"), this, [this, dir = p.romDir]() { navigate(dir); });
        menu->addAction(QStringLiteral("ES-DE folder"), this, [this, dir = p.esdeDir]() { navigate(dir); });
        menu->addAction(QStringLiteral("Media folder"), this, [this, dir = p.effectiveMediaDir()]() { navigate(dir); });
    }
    // SD cards / USB drives
    const ShellResult r = AdbClient::shell(m_serial, QStringLiteral("ls /storage"), 5000);
    if (r.ok)
    {
        bool first = true;
        for (const QString& name : r.out().split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts))
        {
            if (name == QLatin1String("emulated") || name == QLatin1String("self"))
                continue;
            if (first)
            {
                menu->addSeparator();
                first = false;
            }
            const QString dir = QStringLiteral("/storage/") + name;
            menu->addAction(QStringLiteral("Storage %1").arg(name), this, [this, dir]() { navigate(dir); });
        }
    }
    menu->addSeparator();
    menu->addAction(QStringLiteral("Root (/)"), this, [this]() { navigate(QStringLiteral("/")); });
}

QStringList FileManagerWidget::selectedRemotePaths() const
{
    QStringList out;
    for (const QModelIndex& idx : m_view->selectionModel()->selectedRows(0))
    {
        const QStandardItem* item = itemAt(idx);
        const QString path = item ? item->data(PathRole).toString() : QString();
        if (!path.isEmpty())
            out << path;
    }
    // A folder and something inside it: the folder covers both.
    std::sort(out.begin(), out.end());
    QStringList result;
    for (const QString& p : out)
    {
        if (result.isEmpty() || !isUnder(p, result.last()))
            result << p;
    }
    return result;
}

QString FileManagerWidget::targetDir() const
{
    const QModelIndexList rows = m_view->selectionModel()->selectedRows(0);
    if (rows.size() == 1)
    {
        if (const QStandardItem* item = itemAt(rows.first()))
        {
            const QString path = item->data(PathRole).toString();
            if (!path.isEmpty())
                return item->data(IsDirRole).toBool() ? path : parentPath(path);
        }
    }
    return m_path;
}

void FileManagerWidget::updateActions()
{
    const bool device = !m_serial.isEmpty() && !m_path.isEmpty();
    const int selected = m_view->selectionModel()->selectedRows().size();
    m_backAction->setEnabled(device && !m_history.isEmpty());
    m_upAction->setEnabled(device && m_path != QLatin1String("/"));
    m_refreshAction->setEnabled(device);
    m_places->setEnabled(!m_serial.isEmpty());
    m_uploadFilesAction->setEnabled(device);
    m_uploadFolderAction->setEnabled(device);
    m_newFolderAction->setEnabled(device);
    m_downloadAction->setEnabled(device && selected > 0);
    m_renameAction->setEnabled(device && selected == 1);
    m_deleteAction->setEnabled(device && selected > 0);
    m_copyAction->setEnabled(device && selected > 0);
    m_pasteAction->setEnabled(device);
    if (device)
    {
        const QString tip = QStringLiteral("Into %1").arg(targetDir());
        m_uploadFilesAction->setToolTip(tip);
        m_uploadFolderAction->setToolTip(tip);
        m_newFolderAction->setToolTip(QStringLiteral("In %1").arg(targetDir()));
    }
}

void FileManagerWidget::showContextMenu(const QPoint& pos)
{
    QMenu menu(this);
    const QModelIndexList rows = m_view->selectionModel()->selectedRows(0);
    if (rows.size() == 1)
    {
        const QStandardItem* item = itemAt(rows.first());
        if (item && item->data(IsDirRole).toBool())
        {
            const QString path = item->data(PathRole).toString();
            menu.addAction(style()->standardIcon(QStyle::SP_DirOpenIcon), QStringLiteral("Open as top folder"), this,
                           [this, path]() { navigate(path); });
            menu.addSeparator();
        }
    }
    menu.addAction(m_downloadAction);
    menu.addAction(m_copyAction);
    menu.addAction(m_pasteAction);
    menu.addAction(m_renameAction);
    menu.addAction(m_deleteAction);
    menu.addSeparator();
    menu.addAction(m_uploadFilesAction);
    menu.addAction(m_uploadFolderAction);
    menu.addAction(m_newFolderAction);
    menu.addSeparator();
    menu.addAction(m_refreshAction);
    menu.exec(m_view->viewport()->mapToGlobal(pos));
}

void FileManagerWidget::uploadFiles()
{
    const QString target = targetDir();
    const QStringList files = QFileDialog::getOpenFileNames(this, QStringLiteral("Upload files to %1").arg(target), AppSettings::lastLocalDir());
    if (files.isEmpty())
        return;
    AppSettings::setLastLocalDir(QFileInfo(files.first()).absolutePath());
    upload(files, target);
}

void FileManagerWidget::uploadFolder()
{
    const QString target = targetDir();
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("Upload folder to %1").arg(target), AppSettings::lastLocalDir());
    if (dir.isEmpty())
        return;
    AppSettings::setLastLocalDir(QFileInfo(dir).absolutePath());
    upload({dir}, target);
}

void FileManagerWidget::upload(const QStringList& localPaths, const QString& remoteDir)
{
    if (m_serial.isEmpty() || localPaths.isEmpty())
        return;
    auto* job = new TransferJob(m_serial, TransferJob::Upload, localPaths, remoteDir);
    TransferProgressDialog::run(this, job, QStringLiteral("Uploading to %1").arg(remoteDir), true);
    revealDir(remoteDir);
}

void FileManagerWidget::download()
{
    const QStringList remote = selectedRemotePaths();
    if (remote.isEmpty())
        return;
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("Download to"), AppSettings::lastLocalDir());
    if (dir.isEmpty())
        return;
    AppSettings::setLastLocalDir(dir);
    auto* job = new TransferJob(m_serial, TransferJob::Download, remote, dir);
    TransferProgressDialog::run(this, job, QStringLiteral("Downloading"), true);
}

void FileManagerWidget::newFolder()
{
    const QString target = targetDir();
    bool ok = false;
    const QString name = QInputDialog::getText(this, QStringLiteral("New folder"), QStringLiteral("New folder in %1:").arg(target),
                                               QLineEdit::Normal, QString(), &ok)
                             .trimmed();
    if (!ok || name.isEmpty())
        return;
    if (name.contains(QLatin1Char('/')))
    {
        QMessageBox::warning(this, QStringLiteral("New folder"), QStringLiteral("Folder names cannot contain '/'."));
        return;
    }
    const ShellResult r = AdbClient::shell(m_serial, QStringLiteral("mkdir -- %1").arg(Shell::quote(joinPath(target, name))), 15000);
    if (!r.success())
        QMessageBox::warning(this, QStringLiteral("New folder"), r.ok ? r.err() : r.error);
    revealDir(target);
}

void FileManagerWidget::renameSelected()
{
    const QStringList paths = selectedRemotePaths();
    if (paths.size() != 1)
        return;
    const QString oldPath = paths.first();
    const QString dir = parentPath(oldPath);
    const QString oldName = oldPath.section(QLatin1Char('/'), -1);
    bool ok = false;
    const QString name = QInputDialog::getText(this, QStringLiteral("Rename"), QStringLiteral("New name:"), QLineEdit::Normal, oldName, &ok).trimmed();
    if (!ok || name.isEmpty() || name == oldName || name.contains(QLatin1Char('/')))
        return;
    const ShellResult r =
        AdbClient::shell(m_serial, QStringLiteral("mv -n -- %1 %2").arg(Shell::quote(oldPath), Shell::quote(joinPath(dir, name))), 30000);
    if (!r.success())
        QMessageBox::warning(this, QStringLiteral("Rename"), r.ok ? r.err() : r.error);
    if (oldPath == m_path)
        navigate(joinPath(dir, name), false);
    else
        reloadDir(dir);
}

void FileManagerWidget::deleteSelected()
{
    const QStringList paths = selectedRemotePaths();
    if (paths.isEmpty())
        return;
    const QString what = paths.size() == 1 ? QStringLiteral("\"%1\"").arg(paths.first().section(QLatin1Char('/'), -1))
                                           : QStringLiteral("%1 items").arg(paths.size());
    if (QMessageBox::warning(this, QStringLiteral("Delete"),
                             QStringLiteral("Permanently delete %1 from the device? Folders are deleted with everything inside.").arg(what),
                             QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
        return;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QString errors;
    for (const QString& cmd : Shell::batchCommands(QStringLiteral("rm -rf --"), paths))
    {
        const ShellResult r = AdbClient::shell(m_serial, cmd, 300000);
        if (!r.success())
            errors += (r.ok ? r.err() : r.error) + QLatin1Char('\n');
    }
    QApplication::restoreOverrideCursor();
    if (!errors.trimmed().isEmpty())
        QMessageBox::warning(this, QStringLiteral("Delete"), errors.trimmed());

    QStringList dirs;
    for (const QString& p : paths)
        dirs << parentPath(p);
    reloadDirs(dirs);
}

void FileManagerWidget::reloadDirs(QStringList dirs)
{
    dirs.removeDuplicates();
    std::sort(dirs.begin(), dirs.end());
    QStringList outer;
    for (const QString& d : dirs)
    {
        if (outer.isEmpty() || !isUnder(d, outer.last()))
            outer << d;
    }
    for (const QString& d : outer)
        reloadDir(d);
}

void FileManagerWidget::copySelected()
{
    const QStringList paths = selectedRemotePaths();
    if (paths.isEmpty())
        return;
    QMimeData* mime = devicePathsMime(m_serial, paths);
    mime->setText(paths.join(QLatin1Char('\n'))); // pasting into a text editor gives the paths
    QApplication::clipboard()->setMimeData(mime);
    m_status->setText(QStringLiteral("Copied %1. Select a folder and press Ctrl+V to paste.").arg(Format::count(paths.size(), QStringLiteral("item"))));
}

void FileManagerWidget::paste()
{
    if (m_serial.isEmpty() || m_path.isEmpty())
        return;
    const QMimeData* mime = QApplication::clipboard()->mimeData();
    const QString dest = targetDir();
    const QStringList paths = devicePaths(mime, m_serial);
    if (!paths.isEmpty())
    {
        transferOnDevice(paths, dest, false);
        return;
    }
    const QStringList files = localFiles(mime);
    if (!files.isEmpty())
        upload(files, dest);
}

void FileManagerWidget::transferOnDevice(const QStringList& paths, const QString& destDir, bool move)
{
    QStringList sources;
    QStringList sourceDirs;
    for (const QString& p : paths)
    {
        if (parentPath(p) != destDir)
        {
            sources << p;
            sourceDirs << parentPath(p);
        }
    }
    if (sources.isEmpty())
    {
        m_status->setText(QStringLiteral("Already in %1.").arg(destDir));
        return;
    }
    const QString problem = TransferJob::checkOnDevice(sources, destDir);
    if (!problem.isEmpty())
    {
        QMessageBox::warning(this, move ? QStringLiteral("Move") : QStringLiteral("Copy"), problem);
        return;
    }
    auto* job = new TransferJob(m_serial, move ? TransferJob::MoveOnDevice : TransferJob::CopyOnDevice, sources, destDir);
    TransferProgressDialog::run(this, job, QStringLiteral("%1 to %2").arg(move ? QStringLiteral("Moving") : QStringLiteral("Copying"), destDir), true);
    if (move)
        reloadDirs(sourceDirs);
    revealDir(destDir);
}

QString FileManagerWidget::dropTargetDir(const QPoint& pos) const
{
    QString target = m_path;
    if (const QStandardItem* item = itemAt(m_view->indexAt(pos)))
    {
        if (item->data(PathRole).toString().isEmpty() && item->parent())
            item = item->parent(); // the "Loading..." row of a folder
        const QString path = item->data(PathRole).toString();
        if (!path.isEmpty())
            target = item->data(IsDirRole).toBool() ? path : parentPath(path);
    }
    return target;
}

void FileManagerWidget::setDropHighlight(const QString& dir)
{
    if (dir == m_dropHighlight)
        return;
    auto paintRow = [this](const QString& path, const QVariant& brush) {
        QStandardItem* item = path.isEmpty() ? nullptr : itemForPath(path);
        if (!item || item == m_model->invisibleRootItem())
            return;
        QStandardItem* parent = item->parent();
        for (int col = 0; col < m_model->columnCount(); ++col)
        {
            QStandardItem* cell = parent ? parent->child(item->row(), col) : m_model->item(item->row(), col);
            if (cell)
                cell->setData(brush, Qt::BackgroundRole);
        }
    };
    paintRow(m_dropHighlight, QVariant());
    QColor color = palette().color(QPalette::Highlight);
    color.setAlpha(80);
    paintRow(dir, QBrush(color));
    m_dropHighlight = dir;
}

void FileManagerWidget::fitColumns()
{
    if (m_userSizedColumns)
        return;
    m_fittingColumns = true;
    int rest = m_view->viewport()->width();
    for (int col = 1; col < m_model->columnCount(); ++col)
    {
        m_view->resizeColumnToContents(col);
        rest -= m_view->columnWidth(col);
    }
    m_view->setColumnWidth(0, qMax(150, rest));
    m_fittingColumns = false;
}

bool FileManagerWidget::eventFilter(QObject* watched, QEvent* event)
{
    if (watched != m_view->viewport())
        return QWidget::eventFilter(watched, event);
    switch (event->type())
    {
    case QEvent::Resize:
        fitColumns();
        return QWidget::eventFilter(watched, event);
    case QEvent::DragEnter:
    case QEvent::DragMove:
    {
        auto* e = static_cast<QDragMoveEvent*>(event);
        Qt::DropAction action = Qt::IgnoreAction;
        bool usable = false;
        const QString target = dropTargetDir(e->position().toPoint());
        if (!m_serial.isEmpty() && !m_path.isEmpty())
        {
            const QStringList paths = devicePaths(e->mimeData(), m_serial);
            if (!paths.isEmpty())
            {
                // Moving within the device; Shift copies. Nothing to do when everything already is in the target.
                usable = true;
                const bool elsewhere = std::any_of(paths.begin(), paths.end(), [&target](const QString& p) { return parentPath(p) != target; });
                if (elsewhere && TransferJob::checkOnDevice(paths, target).isEmpty())
                    action = (e->modifiers() & Qt::ShiftModifier) ? Qt::CopyAction : Qt::MoveAction;
            }
            else if (!localFiles(e->mimeData()).isEmpty())
            {
                usable = true;
                action = Qt::CopyAction;
            }
        }
        if (action == Qt::IgnoreAction)
        {
            setDropHighlight({});
            // A drag from this view enters over the dragged items, where it can't be dropped. Refusing the enter
            // event would refuse the whole drag, so accept it and let the move events refuse single positions.
            if (event->type() == QEvent::DragEnter && usable)
                e->accept();
            else
                e->ignore();
            return true;
        }
        setDropHighlight(target);
        e->setDropAction(action);
        e->accept();
        return true;
    }
    case QEvent::DragLeave:
        setDropHighlight({});
        return QWidget::eventFilter(watched, event);
    case QEvent::Drop:
    {
        auto* e = static_cast<QDropEvent*>(event);
        setDropHighlight({});
        const QString target = dropTargetDir(e->position().toPoint());
        // Deferred, so the drag source (Explorer, Finder or this view) is not blocked by our modal dialog.
        const QStringList paths = devicePaths(e->mimeData(), m_serial);
        if (!paths.isEmpty())
        {
            const bool move = !(e->modifiers() & Qt::ShiftModifier);
            e->setDropAction(move ? Qt::MoveAction : Qt::CopyAction);
            e->accept();
            QMetaObject::invokeMethod(this, [this, paths, target, move]() { transferOnDevice(paths, target, move); }, Qt::QueuedConnection);
            return true;
        }
        const QStringList files = localFiles(e->mimeData());
        if (files.isEmpty())
            return true;
        e->acceptProposedAction();
        QMetaObject::invokeMethod(this, [this, files, target]() { upload(files, target); }, Qt::QueuedConnection);
        return true;
    }
    default:
        return QWidget::eventFilter(watched, event);
    }
}
