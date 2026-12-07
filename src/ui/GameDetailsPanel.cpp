#include "ui/GameDetailsPanel.hpp"

#include "esde/EsdeSystems.hpp"
#include "ui/GameTableModel.hpp"
#include "util/Format.hpp"

#include <QHeaderView>
#include <QImageReader>
#include <QDir>
#include <QEvent>
#include <QLabel>
#include <QMenu>
#include <QPixmap>
#include <QSplitter>
#include <QTextBrowser>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace
{
constexpr int MediaIndexRole = Qt::UserRole + 1;

QString formatDate(const QString& esdeDate)
{
    // 19940101T000000
    if (esdeDate.size() < 8)
        return esdeDate;
    return QStringLiteral("%1-%2-%3").arg(esdeDate.left(4), esdeDate.mid(4, 2), esdeDate.mid(6, 2));
}
} // namespace

GameDetailsPanel::GameDetailsPanel(QWidget* parent)
    : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);

    m_image = new QLabel(this);
    m_image->setAlignment(Qt::AlignCenter);
    m_image->setMinimumHeight(160);
    m_image->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    m_image->setStyleSheet(QStringLiteral("QLabel { background: palette(base); border-radius: 6px; }"));

    m_title = new QLabel(this);
    m_title->setWordWrap(true);
    QFont f = m_title->font();
    f.setPointSizeF(f.pointSizeF() * 1.3);
    f.setBold(true);
    m_title->setFont(f);
    m_title->setTextInteractionFlags(Qt::TextSelectableByMouse);

    m_meta = new QLabel(this);
    m_meta->setWordWrap(true);
    m_meta->setTextFormat(Qt::RichText);
    m_meta->setTextInteractionFlags(Qt::TextSelectableByMouse);

    m_description = new QTextBrowser(this);
    m_description->setOpenExternalLinks(true);

    m_files = new QTreeWidget(this);
    m_files->setHeaderLabels({QStringLiteral("File"), QStringLiteral("Size"), QStringLiteral("Device")});
    m_files->setRootIsDecorated(true);
    m_files->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_files->setTextElideMode(Qt::ElideMiddle);
    QHeaderView* header = m_files->header();
    header->setSectionResizeMode(QHeaderView::Interactive);
    header->setStretchLastSection(false);
    header->setMinimumSectionSize(40);
    header->setContextMenuPolicy(Qt::CustomContextMenu);
    header->setToolTip(QStringLiteral("Drag the column edges to resize; double-click an edge to fit its contents"));
    connect(header, &QHeaderView::sectionResized, this, [this]() {
        if (!m_fittingColumns)
            m_userSizedColumns = true;
    });
    connect(header, &QHeaderView::customContextMenuRequested, this, [this, header](const QPoint& pos) {
        QMenu menu(this);
        menu.addAction(QStringLiteral("Reset column widths"), this, [this]() {
            m_userSizedColumns = false;
            fitFileColumns();
        });
        menu.exec(header->mapToGlobal(pos));
    });
    m_files->viewport()->installEventFilter(this); // also resized when a scroll bar appears
    connect(m_files, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item) {
        const QVariant media = item->data(0, MediaIndexRole);
        if (media.isValid() && m_row >= 0)
            Q_EMIT compareMediaRequested(m_row, media.toInt());
    });

    auto* splitter = new QSplitter(Qt::Vertical, this);
    splitter->addWidget(m_image);
    auto* info = new QWidget(splitter);
    auto* infoLayout = new QVBoxLayout(info);
    infoLayout->setContentsMargins(0, 0, 0, 0);
    infoLayout->addWidget(m_title);
    infoLayout->addWidget(m_meta);
    infoLayout->addWidget(m_description, 1);
    splitter->addWidget(info);
    splitter->addWidget(m_files);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 3);
    splitter->setStretchFactor(2, 2);
    layout->addWidget(splitter);
    clear();
}

void GameDetailsPanel::clear()
{
    m_row = -1;
    m_imagePath.clear();
    m_pixmap = QPixmap();
    m_image->setPixmap(QPixmap());
    m_image->setText(QStringLiteral("No game selected"));
    m_title->clear();
    m_meta->clear();
    m_description->clear();
    m_files->clear();
}

void GameDetailsPanel::showRow(const GameTableModel* model, int sourceRow)
{
    clear();
    if (!model || sourceRow < 0)
        return;
    const auto lib = model->library();
    const bool device = model->hasDevice();
    const QString yes = QStringLiteral("✔");

    if (const DeviceOnlyItem* d = model->deviceOnlyItem(sourceRow))
    {
        m_image->setText(QStringLiteral("Only on the device"));
        m_title->setText(d->relPath.section(QLatin1Char('/'), -1));
        m_meta->setText(QStringLiteral("<b>System:</b> %1<br><b>Size:</b> %2<br><br>"
                                       "This item is on the device but not in your desktop library. "
                                       "Untick it to delete it from the device on the next sync.")
                            .arg(EsdeSystems::fullName(d->system).toHtmlEscaped(), Format::size(d->size)));
        auto* root = new QTreeWidgetItem(m_files, {QStringLiteral("ROM files")});
        for (const QString& f : d->files)
            new QTreeWidgetItem(root, {f, QString(), yes});
        root->setExpanded(true);
        fitFileColumns();
        return;
    }

    const Game* g = model->game(sourceRow);
    if (!g || !lib)
        return;
    m_row = sourceRow;

    // Preview image
    for (const QString& type : EsdeSystems::previewMediaTypes())
    {
        for (const MediaFile& m : g->media)
        {
            const QString ext = m.relPath.section(QLatin1Char('.'), -1).toLower();
            if (m.type == type && (ext == QLatin1String("png") || ext == QLatin1String("jpg") || ext == QLatin1String("jpeg") ||
                                   ext == QLatin1String("webp") || ext == QLatin1String("gif")))
            {
                m_imagePath = lib->localMediaPath(*g, m);
                break;
            }
        }
        if (!m_imagePath.isEmpty())
            break;
    }
    if (!m_imagePath.isEmpty())
    {
        QImageReader reader(m_imagePath);
        reader.setAutoTransform(true);
        const QSize sz = reader.size();
        if (sz.isValid() && (sz.width() > 1200 || sz.height() > 1200))
            reader.setScaledSize(sz.scaled(1200, 1200, Qt::KeepAspectRatio));
        const QImage img = reader.read();
        if (!img.isNull())
            m_pixmap = QPixmap::fromImage(img);
    }
    if (m_pixmap.isNull())
        m_image->setText(QStringLiteral("No artwork"));
    updateImage();

    m_title->setText(g->name);
    QStringList meta;
    auto add = [&meta](const QString& label, const QString& value) {
        if (!value.trimmed().isEmpty())
            meta << QStringLiteral("<b>%1:</b> %2").arg(label, value.toHtmlEscaped());
    };
    add(QStringLiteral("System"), EsdeSystems::fullName(g->system));
    add(QStringLiteral("Released"), formatDate(g->releaseDate));
    add(QStringLiteral("Developer"), g->developer);
    add(QStringLiteral("Publisher"), g->publisher);
    add(QStringLiteral("Genre"), g->genre);
    add(QStringLiteral("Players"), g->players);
    if (g->rating >= 0)
        add(QStringLiteral("Rating"), QStringLiteral("%1 / 5").arg(g->rating * 5.0, 0, 'f', 1));
    add(QStringLiteral("Size"), Format::size(g->totalSize) + (g->mediaSize > 0 ? QStringLiteral(" (+%1 media)").arg(Format::size(g->mediaSize)) : QString()));
    const QStringList collections = model->collectionsOf(g->key); // merged with the device's, with pending edits
    if (!collections.isEmpty())
        add(QStringLiteral("Collections"), collections.join(QStringLiteral(", ")));
    QStringList flags;
    if (g->favorite)
        flags << QStringLiteral("favorite");
    if (g->hidden)
        flags << QStringLiteral("hidden in ES-DE");
    if (!g->hasMetadata)
        flags << QStringLiteral("not scraped");
    add(QStringLiteral("Flags"), flags.join(QStringLiteral(", ")));
    m_meta->setText(meta.join(QStringLiteral("<br>")));
    m_description->setPlainText(g->description);

    auto* roms = new QTreeWidgetItem(m_files, {QStringLiteral("ROM files (%1)").arg(g->files.size()), Format::size(g->totalSize)});
    const GameDeviceStatus& st = model->status(sourceRow);
    const DeviceState& state = model->deviceState();
    const bool onDevice = device && st.presence != Presence::Absent;

    // Device column of one file: present, different size, missing, or (media) a type that is not synced.
    const QColor missingColor(200, 40, 40);
    const QColor sizeColor(190, 110, 0);
    const QColor mutedColor = palette().color(QPalette::Disabled, QPalette::Text);
    int missing = 0, differing = 0; // media files the next sync would copy
    auto markFile = [&](QTreeWidgetItem* item, const QHash<QString, qint64>& files, const QString& key, qint64 size, bool synced) {
        if (!device)
            return;
        const auto it = files.constFind(key);
        if (it != files.constEnd() && it.value() == size)
        {
            item->setText(2, yes);
            item->setToolTip(2, QStringLiteral("On the device"));
        }
        else if (it != files.constEnd())
        {
            ++differing;
            item->setText(2, QStringLiteral("different size"));
            item->setForeground(2, sizeColor);
            item->setToolTip(2, QStringLiteral("On the device with a different size (%1); the next sync replaces it")
                                    .arg(Format::size(it.value())));
        }
        else if (!synced)
        {
            item->setText(2, QStringLiteral("not synced"));
            item->setForeground(2, mutedColor);
            item->setToolTip(2, QStringLiteral("This media type is turned off in Settings › Sync"));
        }
        else if (onDevice)
        {
            ++missing;
            item->setText(2, QStringLiteral("missing"));
            item->setForeground(2, missingColor);
            item->setToolTip(2, QStringLiteral("Not on the device; the next sync copies it if the game stays ticked"));
        }
    };

    for (const GameFile& f : g->files)
    {
        auto* item = new QTreeWidgetItem(roms, {f.relPath, Format::size(f.size), QString()});
        item->setToolTip(0, f.relPath);
        markFile(item, state.romFiles, g->system + QLatin1Char('/') + f.relPath, f.size, true);
    }
    if (device)
    {
        roms->setText(2, QStringLiteral("%1/%2").arg(st.filesPresent).arg(g->files.size()));
        if (st.presence == Presence::Partial)
            roms->setForeground(2, missingColor);
    }
    roms->setExpanded(true);
    missing = differing = 0;
    auto* media = new QTreeWidgetItem(m_files, {QStringLiteral("Media (%1)").arg(g->media.size()), Format::size(g->mediaSize)});
    for (int i = 0; i < g->media.size(); ++i)
    {
        const MediaFile& m = g->media[i];
        auto* item = new QTreeWidgetItem(media, {m.type + QLatin1Char('/') + m.relPath.section(QLatin1Char('/'), -1), Format::size(m.size)});
        item->setData(0, MediaIndexRole, i);
        item->setToolTip(0, QDir::toNativeSeparators(lib->localMediaPath(*g, m)) +
                                (device ? QStringLiteral("\nDouble-click to compare it with the device's copy")
                                        : QStringLiteral("\nDouble-click to preview it")));
        const QString exact = DeviceStatus::mediaKey(*g, m);
        const bool synced = model->mediaTypes().contains(m.type);
        const QString deviceKey = onDevice && synced ? DeviceStatus::deviceMediaKey(*g, m, state) : QString();
        if (!deviceKey.isEmpty() && deviceKey != exact)
        {
            // The same image in another format: the next sync replaces it.
            ++differing;
            item->setText(2, QStringLiteral("different format"));
            item->setForeground(2, sizeColor);
            item->setToolTip(2, QStringLiteral("On the device as %1; the next sync replaces it with this version")
                                    .arg(deviceKey.section(QLatin1Char('/'), -1)));
        }
        else
        {
            markFile(item, state.mediaFiles, exact, m.size, synced);
        }
    }
    if (onDevice)
    {
        QStringList parts;
        if (missing > 0)
            parts << QStringLiteral("%1 missing").arg(missing);
        if (differing > 0)
            parts << QStringLiteral("%1 different").arg(differing);
        media->setText(2, parts.isEmpty() ? yes : parts.join(QStringLiteral(", ")));
        if (!parts.isEmpty())
            media->setForeground(2, missing > 0 ? missingColor : sizeColor);
    }
    media->setExpanded(true);
    fitFileColumns();
}

void GameDetailsPanel::fitFileColumns()
{
    if (m_userSizedColumns)
        return;
    m_fittingColumns = true;
    m_files->resizeColumnToContents(1);
    m_files->resizeColumnToContents(2);
    const int rest = m_files->viewport()->width() - m_files->columnWidth(1) - m_files->columnWidth(2);
    m_files->setColumnWidth(0, qMax(120, rest));
    m_fittingColumns = false;
}

bool GameDetailsPanel::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_files->viewport() && event->type() == QEvent::Resize)
        fitFileColumns();
    return QWidget::eventFilter(watched, event);
}

void GameDetailsPanel::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    updateImage();
}

void GameDetailsPanel::updateImage()
{
    if (m_pixmap.isNull())
        return;
    const QSize target = m_image->size() - QSize(8, 8);
    if (target.width() < 16 || target.height() < 16)
        return;
    const qreal dpr = devicePixelRatioF();
    QPixmap scaled = m_pixmap.scaled(target * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    scaled.setDevicePixelRatio(dpr);
    m_image->setPixmap(scaled);
}
