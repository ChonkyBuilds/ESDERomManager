#include "ui/AppsWidget.hpp"

#include "adb/AdbClient.hpp"
#include "app/AppSettings.hpp"
#include "sync/ApkInstaller.hpp"
#include "ui/DeviceController.hpp"
#include "ui/TransferProgressDialog.hpp"
#include "util/ShellQuote.hpp"

#include <QApplication>
#include <QCheckBox>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrent>

#include <algorithm>

namespace
{
struct Package
{
    QString name;
    QString versionCode;
};
struct PackageList
{
    bool ok = false;
    QString error;
    QVector<Package> packages;
};

PackageList listPackages(const QString& serial, bool includeSystem)
{
    PackageList result;
    const QString filter = includeSystem ? QString() : QStringLiteral(" -3");
    ShellResult r = AdbClient::shell(serial, QStringLiteral("pm list packages%1 --show-versioncode").arg(filter), 60000);
    if (!r.success() || r.out().trimmed().isEmpty())
        r = AdbClient::shell(serial, QStringLiteral("pm list packages%1").arg(filter), 60000);
    if (!r.ok)
    {
        result.error = r.error;
        return result;
    }
    for (const QString& line : r.out().split(QLatin1Char('\n'), Qt::SkipEmptyParts))
    {
        QString t = line.trimmed();
        if (!t.startsWith(QLatin1String("package:")))
            continue;
        t.remove(0, 8);
        Package p;
        const int vc = t.indexOf(QLatin1String(" versionCode:"));
        if (vc >= 0)
        {
            p.versionCode = t.mid(vc + 13).trimmed();
            t.truncate(vc);
        }
        p.name = t.trimmed();
        result.packages << p;
    }
    std::sort(result.packages.begin(), result.packages.end(), [](const Package& a, const Package& b) { return a.name < b.name; });
    result.ok = true;
    return result;
}
} // namespace

AppsWidget::AppsWidget(DeviceController* controller, QWidget* parent)
    : QWidget(parent)
    , m_controller(controller)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);

    auto* drop = new QLabel(QStringLiteral("Drop <b>.apk</b>, <b>.apks</b>, <b>.xapk</b> or <b>.apkm</b> files here to install them "
                                           "on the device, or use <i>Install...</i>."), this);
    drop->setWordWrap(true);
    layout->addWidget(drop);

    auto* row = new QHBoxLayout;
    m_install = new QPushButton(QStringLiteral("Install..."), this);
    m_uninstall = new QPushButton(QStringLiteral("Uninstall"), this);
    m_refresh = new QPushButton(QStringLiteral("Refresh"), this);
    m_filter = new QLineEdit(this);
    m_filter->setPlaceholderText(QStringLiteral("Filter packages"));
    m_filter->setClearButtonEnabled(true);
    m_system = new QCheckBox(QStringLiteral("Show system apps"), this);
    row->addWidget(m_install);
    row->addWidget(m_uninstall);
    row->addWidget(m_refresh);
    row->addSpacing(12);
    row->addWidget(m_filter, 1);
    row->addWidget(m_system);
    layout->addLayout(row);

    m_list = new QTreeWidget(this);
    m_list->setHeaderLabels({QStringLiteral("Package"), QStringLiteral("Version code")});
    m_list->setRootIsDecorated(false);
    m_list->setUniformRowHeights(true);
    m_list->setSortingEnabled(true);
    m_list->sortByColumn(0, Qt::AscendingOrder);
    m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_list->setAcceptDrops(true);
    m_list->viewport()->setAcceptDrops(true);
    m_list->viewport()->installEventFilter(this);
    layout->addWidget(m_list, 1);
    m_status = new QLabel(this);
    layout->addWidget(m_status);

    connect(m_install, &QPushButton::clicked, this, [this]() {
        const QStringList files = QFileDialog::getOpenFileNames(this, QStringLiteral("Install apps"), AppSettings::lastLocalDir(),
                                                                ApkInstallJob::fileDialogFilters().join(QStringLiteral(";;")));
        if (files.isEmpty())
            return;
        AppSettings::setLastLocalDir(QFileInfo(files.first()).absolutePath());
        install(files);
    });
    connect(m_uninstall, &QPushButton::clicked, this, &AppsWidget::uninstallSelected);
    connect(m_refresh, &QPushButton::clicked, this, &AppsWidget::refresh);
    connect(m_filter, &QLineEdit::textChanged, this, &AppsWidget::applyFilter);
    connect(m_system, &QCheckBox::toggled, this, &AppsWidget::refresh);
    connect(m_list, &QTreeWidget::itemSelectionChanged, this, &AppsWidget::updateActions);
    connect(m_controller, &DeviceController::currentDeviceChanged, this, [this]() {
        if (m_serial != m_controller->currentSerial())
            refresh();
    });
    refresh();
}

void AppsWidget::updateActions()
{
    const bool device = !m_controller->currentSerial().isEmpty();
    m_install->setEnabled(device);
    m_refresh->setEnabled(device);
    m_uninstall->setEnabled(device && !m_list->selectedItems().isEmpty());
}

void AppsWidget::refresh()
{
    m_list->clear();
    updateActions();
    const QString serial = m_controller->currentSerial();
    m_serial = serial;
    if (serial.isEmpty())
    {
        m_status->setText(QStringLiteral("No device connected."));
        return;
    }
    m_status->setText(QStringLiteral("Loading packages..."));
    const int request = ++m_request;
    const bool system = m_system->isChecked();
    auto* watcher = new QFutureWatcher<PackageList>(this);
    connect(watcher, &QFutureWatcher<PackageList>::finished, this, [this, watcher, request]() {
        const PackageList list = watcher->result();
        watcher->deleteLater();
        if (request != m_request)
            return;
        if (!list.ok)
        {
            m_status->setText(QStringLiteral("Cannot list packages: %1").arg(list.error));
            return;
        }
        m_list->setSortingEnabled(false);
        for (const Package& p : list.packages)
            new QTreeWidgetItem(m_list, {p.name, p.versionCode});
        m_list->setSortingEnabled(true);
        m_status->setText(QStringLiteral("%1 packages").arg(list.packages.size()));
        applyFilter();
    });
    watcher->setFuture(QtConcurrent::run([serial, system]() { return listPackages(serial, system); }));
}

void AppsWidget::applyFilter()
{
    const QString f = m_filter->text().trimmed();
    for (int i = 0; i < m_list->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem* item = m_list->topLevelItem(i);
        item->setHidden(!f.isEmpty() && !item->text(0).contains(f, Qt::CaseInsensitive));
    }
}

void AppsWidget::install(const QStringList& files)
{
    const QString serial = m_controller->currentSerial();
    if (serial.isEmpty())
    {
        QMessageBox::information(this, QStringLiteral("Install"), QStringLiteral("Connect a device first."));
        return;
    }
    QStringList installable;
    for (const QString& f : files)
    {
        if (ApkInstallJob::isInstallable(f))
            installable << f;
    }
    if (installable.isEmpty())
    {
        QMessageBox::information(this, QStringLiteral("Install"), QStringLiteral("No .apk, .apks, .xapk or .apkm files selected."));
        return;
    }
    auto* job = new ApkInstallJob(serial, m_controller->adbPath(), installable);
    TransferProgressDialog::run(this, job, QStringLiteral("Installing apps"), false);
    refresh();
}

void AppsWidget::uninstallSelected()
{
    const QList<QTreeWidgetItem*> items = m_list->selectedItems();
    if (items.isEmpty())
        return;
    QStringList packages;
    for (QTreeWidgetItem* item : items)
        packages << item->text(0);
    if (QMessageBox::warning(this, QStringLiteral("Uninstall"),
                             QStringLiteral("Uninstall %1 from the device?\n\n%2")
                                 .arg(packages.size() == 1 ? QStringLiteral("this app") : QStringLiteral("%1 apps").arg(packages.size()),
                                      packages.join(QLatin1Char('\n'))),
                             QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
        return;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QStringList failures;
    for (const QString& pkg : packages)
    {
        const ShellResult r = AdbClient::shell(m_controller->currentSerial(), QStringLiteral("pm uninstall %1").arg(Shell::quote(pkg)), 60000);
        if (!r.ok || !r.out().contains(QLatin1String("Success")))
            failures << QStringLiteral("%1: %2").arg(pkg, (r.out() + r.err()).trimmed());
    }
    QApplication::restoreOverrideCursor();
    if (!failures.isEmpty())
        QMessageBox::warning(this, QStringLiteral("Uninstall"), failures.join(QLatin1Char('\n')));
    refresh();
}

bool AppsWidget::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_list->viewport())
    {
        if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove)
        {
            auto* e = static_cast<QDropEvent*>(event);
            if (e->mimeData()->hasUrls())
            {
                e->setDropAction(Qt::CopyAction);
                e->accept();
            }
            else
            {
                e->ignore();
            }
            return true;
        }
        if (event->type() == QEvent::Drop)
        {
            auto* e = static_cast<QDropEvent*>(event);
            QStringList files;
            for (const QUrl& url : e->mimeData()->urls())
            {
                if (url.isLocalFile())
                    files << url.toLocalFile();
            }
            e->acceptProposedAction();
            QMetaObject::invokeMethod(this, [this, files]() { install(files); }, Qt::QueuedConnection);
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}
