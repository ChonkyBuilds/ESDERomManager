#include "ui/RemoteFolderDialog.hpp"

#include "util/Format.hpp"

#include "adb/AdbClient.hpp"
#include "util/ShellQuote.hpp"

#include <QApplication>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QStyle>
#include <QVBoxLayout>

namespace
{
QString parentPath(const QString& path)
{
    if (path == QLatin1String("/") || path.isEmpty())
        return QStringLiteral("/");
    const int slash = path.lastIndexOf(QLatin1Char('/'));
    return slash <= 0 ? QStringLiteral("/") : path.left(slash);
}
} // namespace

RemoteFolderDialog::RemoteFolderDialog(const QString& serial, const QString& startPath, QWidget* parent)
    : QDialog(parent)
    , m_serial(serial)
{
    resize(520, 480);
    auto* layout = new QVBoxLayout(this);
    auto* top = new QHBoxLayout;
    auto* up = new QPushButton(style()->standardIcon(QStyle::SP_FileDialogToParent), QString(), this);
    up->setToolTip(QStringLiteral("Up"));
    m_pathEdit = new QLineEdit(this);
    auto* newFolder = new QPushButton(style()->standardIcon(QStyle::SP_FileDialogNewFolder), QString(), this);
    newFolder->setToolTip(QStringLiteral("New folder"));
    top->addWidget(up);
    top->addWidget(m_pathEdit, 1);
    top->addWidget(newFolder);
    layout->addLayout(top);

    auto* shortcuts = new QHBoxLayout;
    for (const auto& [label, path] : {std::pair{QStringLiteral("Internal storage"), QStringLiteral("/storage/emulated/0")},
                                      std::pair{QStringLiteral("All storage"), QStringLiteral("/storage")}})
    {
        auto* b = new QPushButton(label, this);
        const QString p = path;
        connect(b, &QPushButton::clicked, this, [this, p]() { navigate(p); });
        shortcuts->addWidget(b);
    }
    shortcuts->addStretch();
    layout->addLayout(shortcuts);

    m_list = new QListWidget(this);
    layout->addWidget(m_list, 1);
    m_status = new QLabel(this);
    layout->addWidget(m_status);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Select this folder"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(up, &QPushButton::clicked, this, &RemoteFolderDialog::goUp);
    connect(newFolder, &QPushButton::clicked, this, &RemoteFolderDialog::makeFolder);
    connect(m_pathEdit, &QLineEdit::returnPressed, this, [this]() { navigate(m_pathEdit->text().trimmed()); });
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        const QString base = m_path == QLatin1String("/") ? QString() : m_path;
        navigate(base + QLatin1Char('/') + item->text());
    });

    navigate(startPath.isEmpty() ? QStringLiteral("/storage/emulated/0") : startPath);
}

QString RemoteFolderDialog::selectedPath() const
{
    // A selected (single-clicked) subfolder wins over the current folder.
    if (QListWidgetItem* item = m_list->currentItem(); item && item->isSelected())
    {
        const QString base = m_path == QLatin1String("/") ? QString() : m_path;
        return base + QLatin1Char('/') + item->text();
    }
    return m_path;
}

QString RemoteFolderDialog::getFolder(QWidget* parent, const QString& serial, const QString& title, const QString& startPath)
{
    RemoteFolderDialog dlg(serial, startPath, parent);
    dlg.setWindowTitle(title);
    if (dlg.exec() != QDialog::Accepted)
        return {};
    return dlg.selectedPath();
}

void RemoteFolderDialog::navigate(const QString& pathIn)
{
    QString path = pathIn;
    while (path.size() > 1 && path.endsWith(QLatin1Char('/')))
        path.chop(1);
    if (path.isEmpty())
        path = QStringLiteral("/");

    QApplication::setOverrideCursor(Qt::WaitCursor);
    AdbSync sync(m_serial);
    QVector<RemoteEntry> entries;
    QString err;
    RemoteEntry st;
    bool notFound = false;
    const bool exists = sync.stat(path, &st, &err, &notFound);
    const bool ok = exists && sync.list(path, &entries, &err);
    QApplication::restoreOverrideCursor();

    if (!exists && notFound)
    {
        // Allow picking a folder that does not exist yet (it is created on sync).
        m_path = path;
        m_pathEdit->setText(path);
        m_list->clear();
        m_status->setText(QStringLiteral("This folder does not exist yet; it will be created."));
        return;
    }
    if (!ok)
    {
        m_status->setText(QStringLiteral("Cannot open %1: %2").arg(path, err));
        return;
    }
    m_path = path;
    m_pathEdit->setText(path);
    m_list->clear();
    QStringList dirs;
    for (const RemoteEntry& e : entries)
    {
        if (e.isDir() || e.isLink())
            dirs << e.name;
    }
    dirs.sort(Qt::CaseInsensitive);
    const QIcon icon = style()->standardIcon(QStyle::SP_DirIcon);
    for (const QString& d : dirs)
        new QListWidgetItem(icon, d, m_list);
    m_status->setText(Format::count(dirs.size(), QStringLiteral("folder")));
}

void RemoteFolderDialog::goUp()
{
    navigate(parentPath(m_path));
}

void RemoteFolderDialog::makeFolder()
{
    bool ok = false;
    const QString name = QInputDialog::getText(this, QStringLiteral("New folder"), QStringLiteral("Folder name:"), QLineEdit::Normal, QString(), &ok).trimmed();
    if (!ok || name.isEmpty() || name.contains(QLatin1Char('/')))
        return;
    const QString path = (m_path == QLatin1String("/") ? QString() : m_path) + QLatin1Char('/') + name;
    const ShellResult r = AdbClient::shell(m_serial, QStringLiteral("mkdir -p -- %1").arg(Shell::quote(path)), 15000);
    if (!r.success())
    {
        QMessageBox::warning(this, QStringLiteral("New folder"), QStringLiteral("Could not create the folder: %1").arg(r.ok ? r.err() : r.error));
        return;
    }
    navigate(path);
}
