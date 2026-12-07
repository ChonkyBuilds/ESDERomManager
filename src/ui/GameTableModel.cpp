#include "ui/GameTableModel.hpp"

#include "esde/Collections.hpp"
#include "esde/EsdeSystems.hpp"
#include "util/Format.hpp"

#include <QApplication>
#include <QBrush>
#include <QColor>
#include <QFont>
#include <QPalette>

namespace
{
QColor pendingColor(GameTableModel::Pending p)
{
    switch (p)
    {
    case GameTableModel::Pending::Copy:
        return QColor(0x2e, 0x9d, 0x4f);
    case GameTableModel::Pending::Update:
        return QColor(0x2f, 0x7f, 0xd8);
    case GameTableModel::Pending::Delete:
        return QColor(0xd8, 0x3b, 0x3b);
    default:
        return {};
    }
}
} // namespace

GameTableModel::GameTableModel(QObject* parent)
    : QAbstractTableModel(parent)
{
}

void GameTableModel::setLibrary(std::shared_ptr<const Library> library)
{
    beginResetModel();
    m_library = std::move(library);
    m_deviceOnly.clear();
    m_hasDevice = false;
    m_state = DeviceState();
    rebuildRows();
    rebuildCollections();
    endResetModel();
    Q_EMIT checkStatesChanged();
    Q_EMIT collectionsChanged();
}

void GameTableModel::replaceLibrary(std::shared_ptr<const Library> library)
{
    if (!library || !m_library || library->games.size() != m_library->games.size())
    {
        setLibrary(std::move(library));
        return;
    }
    m_library = std::move(library);
    rebuildCollections();
    if (!m_rows.isEmpty())
        Q_EMIT dataChanged(index(0, 0), index(m_rows.size() - 1, ColCount - 1));
    Q_EMIT collectionsChanged();
}

void GameTableModel::setDeviceState(const DeviceState& state, const QSet<QString>& mediaTypes, const QSet<QString>& ignoredExtensions)
{
    beginResetModel();
    m_state = state;
    m_mediaTypes = mediaTypes;
    m_hasDevice = state.valid;
    m_deviceOnly = (m_library && m_hasDevice) ? DeviceStatus::findDeviceOnly(*m_library, state, ignoredExtensions)
                                              : QVector<DeviceOnlyItem>();
    rebuildRows();
    for (Row& r : m_rows)
    {
        if (r.gameIndex >= 0)
        {
            r.status = DeviceStatus::compute(m_library->games[r.gameIndex], state, mediaTypes);
            r.checked = r.status.presence != Presence::Absent;
        }
        else
        {
            r.status.presence = Presence::Present;
            r.checked = true;
        }
    }
    rebuildCollections();
    endResetModel();
    Q_EMIT checkStatesChanged();
    Q_EMIT collectionsChanged();
}

void GameTableModel::setMediaTypes(const QSet<QString>& mediaTypes)
{
    m_mediaTypes = mediaTypes;
    if (!m_hasDevice || !m_library)
        return;
    for (Row& r : m_rows)
    {
        if (r.gameIndex >= 0)
            r.status = DeviceStatus::compute(m_library->games[r.gameIndex], m_state, mediaTypes);
    }
    if (!m_rows.isEmpty())
        Q_EMIT dataChanged(index(0, 0), index(m_rows.size() - 1, ColCount - 1));
    Q_EMIT checkStatesChanged();
}

void GameTableModel::clearDevice()
{
    beginResetModel();
    m_state = DeviceState();
    m_hasDevice = false;
    m_deviceOnly.clear();
    rebuildRows();
    rebuildCollections();
    endResetModel();
    Q_EMIT checkStatesChanged();
    Q_EMIT collectionsChanged();
}

void GameTableModel::rebuildCollections()
{
    if (!m_library)
        m_baseCollections.clear();
    else if (m_hasDevice)
        m_baseCollections = Collections::mergeAll(m_library->collections, m_state.collections);
    else
        m_baseCollections = m_library->collections;
    m_collections.clear();
    m_collectionSets.clear();
    for (auto it = m_baseCollections.constBegin(); it != m_baseCollections.constEnd(); ++it)
        applyCollectionEdits(it.key());
    if (!m_collections.contains(m_currentCollection))
        m_currentCollection.clear();
}

void GameTableModel::applyCollectionEdits(const QString& name)
{
    QStringList keys = m_baseCollections.value(name);
    const auto edit = m_collectionEdits.constFind(name);
    if (edit != m_collectionEdits.constEnd())
    {
        keys.removeIf([&](const QString& key) { return edit->removed.contains(key); });
        for (const QString& key : edit->added)
        {
            if (!keys.contains(key))
                keys << key;
        }
    }
    m_collectionSets.insert(name, QSet<QString>(keys.begin(), keys.end()));
    m_collections.insert(name, std::move(keys));
}

QStringList GameTableModel::collectionsOf(const QString& key) const
{
    QStringList names;
    for (auto it = m_collectionSets.constBegin(); it != m_collectionSets.constEnd(); ++it)
    {
        if (it.value().contains(key))
            names << it.key();
    }
    names.sort(Qt::CaseInsensitive);
    return names;
}

bool GameTableModel::isInCollection(int row, const QString& name) const
{
    const auto it = m_collectionSets.constFind(name);
    return it != m_collectionSets.constEnd() && it.value().contains(key(row));
}

void GameTableModel::setCurrentCollection(const QString& name)
{
    if (name == m_currentCollection || (!name.isEmpty() && !m_collections.contains(name)))
        return;
    m_currentCollection = name;
    Q_EMIT headerDataChanged(Qt::Horizontal, ColCollection, ColCollection);
    if (!m_rows.isEmpty())
        Q_EMIT dataChanged(index(0, ColCollection), index(m_rows.size() - 1, ColCollection));
}

void GameTableModel::setInCurrentCollection(const QVector<int>& rows, bool in)
{
    const QString name = m_currentCollection;
    if (name.isEmpty() || rows.isEmpty())
        return;
    const QStringList baseList = m_baseCollections.value(name);
    const QSet<QString> base(baseList.begin(), baseList.end());
    const QSet<QString> current = m_collectionSets.value(name);
    CollectionEdit edit = m_collectionEdits.value(name);
    int minRow = INT_MAX, maxRow = -1;
    for (int row : rows)
    {
        if (row < 0 || row >= m_rows.size())
            continue;
        const QString k = key(row);
        if (current.contains(k) == in)
            continue;
        if (in)
        {
            edit.removed.remove(k);
            if (!base.contains(k) && !edit.added.contains(k))
                edit.added << k;
        }
        else
        {
            edit.added.removeAll(k);
            if (base.contains(k))
                edit.removed.insert(k);
        }
        minRow = qMin(minRow, row);
        maxRow = qMax(maxRow, row);
    }
    if (maxRow < 0)
        return;
    if (edit.added.isEmpty() && edit.removed.isEmpty())
        m_collectionEdits.remove(name);
    else
        m_collectionEdits.insert(name, edit);
    applyCollectionEdits(name);
    Q_EMIT dataChanged(index(minRow, ColCollection), index(maxRow, ColCollection));
    Q_EMIT collectionsChanged();
}

QStringList GameTableModel::editedCollections() const
{
    QStringList names;
    for (auto it = m_collectionEdits.constBegin(); it != m_collectionEdits.constEnd(); ++it)
    {
        if (m_collections.value(it.key()) != m_baseCollections.value(it.key()))
            names << it.key();
    }
    return names;
}

void GameTableModel::clearCollectionEdits(const QStringList& names)
{
    bool changed = false;
    for (const QString& name : names)
    {
        if (m_collectionEdits.remove(name) > 0 && m_baseCollections.contains(name))
        {
            applyCollectionEdits(name);
            changed = true;
        }
    }
    if (!changed)
        return;
    if (!m_rows.isEmpty())
        Q_EMIT dataChanged(index(0, ColCollection), index(m_rows.size() - 1, ColCollection));
    Q_EMIT collectionsChanged();
}

void GameTableModel::rebuildRows()
{
    m_rows.clear();
    m_rowByKey.clear();
    if (!m_library)
        return;
    m_rows.reserve(m_library->games.size() + m_deviceOnly.size());
    for (int i = 0; i < m_library->games.size(); ++i)
    {
        Row r;
        r.gameIndex = i;
        m_rowByKey.insert(m_library->games[i].key, m_rows.size());
        m_rows.append(r);
    }
    for (int i = 0; i < m_deviceOnly.size(); ++i)
    {
        Row r;
        r.deviceOnlyIndex = i;
        r.checked = true;
        r.status.presence = Presence::Present;
        m_rowByKey.insert(m_deviceOnly[i].key, m_rows.size());
        m_rows.append(r);
    }
}

int GameTableModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

int GameTableModel::columnCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : ColCount;
}

const Game* GameTableModel::game(int row) const
{
    if (row < 0 || row >= m_rows.size() || m_rows[row].gameIndex < 0)
        return nullptr;
    return &m_library->games[m_rows[row].gameIndex];
}

const DeviceOnlyItem* GameTableModel::deviceOnlyItem(int row) const
{
    if (row < 0 || row >= m_rows.size() || m_rows[row].deviceOnlyIndex < 0)
        return nullptr;
    return &m_deviceOnly[m_rows[row].deviceOnlyIndex];
}

QString GameTableModel::system(int row) const
{
    if (const Game* g = game(row))
        return g->system;
    if (const DeviceOnlyItem* d = deviceOnlyItem(row))
        return d->system;
    return {};
}

QString GameTableModel::key(int row) const
{
    if (const Game* g = game(row))
        return g->key;
    if (const DeviceOnlyItem* d = deviceOnlyItem(row))
        return d->key;
    return {};
}

QString GameTableModel::displayName(int row) const
{
    if (const Game* g = game(row))
        return g->name;
    if (const DeviceOnlyItem* d = deviceOnlyItem(row))
        return d->relPath.section(QLatin1Char('/'), -1);
    return {};
}

bool GameTableModel::isHidden(int row) const
{
    const Game* g = game(row);
    return g && g->hidden;
}

Presence GameTableModel::presence(int row) const
{
    return m_rows[row].status.presence;
}

GameTableModel::Pending GameTableModel::pending(int row) const
{
    if (!m_hasDevice)
        return Pending::None;
    const Row& r = m_rows[row];
    if (r.deviceOnlyIndex >= 0)
        return r.checked ? Pending::None : Pending::Delete;
    if (r.checked)
    {
        if (r.status.presence == Presence::Absent)
            return Pending::Copy;
        if (r.status.presence == Presence::Partial || r.status.mediaMissing > 0)
            return Pending::Update;
        return Pending::None;
    }
    return r.status.presence == Presence::Absent ? Pending::None : Pending::Delete;
}

int GameTableModel::rowForKey(const QString& key) const
{
    return m_rowByKey.value(key, -1);
}

qint64 GameTableModel::rowSize(const Row& row) const
{
    if (row.gameIndex >= 0)
        return m_library->games[row.gameIndex].totalSize;
    if (row.deviceOnlyIndex >= 0)
        return m_deviceOnly[row.deviceOnlyIndex].size;
    return 0;
}

QString GameTableModel::statusText(const Row& row) const
{
    if (!m_hasDevice)
        return QString();
    if (row.deviceOnlyIndex >= 0)
        return QStringLiteral("Only on device");
    const Game& g = m_library->games[row.gameIndex];
    switch (row.status.presence)
    {
    case Presence::Present:
        return row.status.mediaMissing > 0 ? QStringLiteral("On device (%1 media missing)").arg(row.status.mediaMissing)
                                           : QStringLiteral("On device");
    case Presence::Partial:
        return QStringLiteral("Incomplete (%1/%2 files)").arg(row.status.filesPresent).arg(g.files.size());
    default:
        return QStringLiteral("Not on device");
    }
}

QVariant GameTableModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size())
        return {};
    const Row& r = m_rows[index.row()];
    const Game* g = r.gameIndex >= 0 ? &m_library->games[r.gameIndex] : nullptr;
    const DeviceOnlyItem* d = r.deviceOnlyIndex >= 0 ? &m_deviceOnly[r.deviceOnlyIndex] : nullptr;
    const int col = index.column();

    if (role == KeyRole)
        return g ? g->key : d->key;

    if (role == Qt::CheckStateRole && col == ColName && m_hasDevice)
        return r.checked ? Qt::Checked : Qt::Unchecked;
    if (col == ColCollection)
    {
        if (m_currentCollection.isEmpty())
            return {};
        const bool in = isInCollection(index.row(), m_currentCollection);
        if (role == Qt::CheckStateRole)
            return in ? Qt::Checked : Qt::Unchecked;
        if (role == SortRole)
            return in ? 1 : 0;
        if (role == Qt::ToolTipRole)
            return (in ? QStringLiteral("In the custom collection “%1”") : QStringLiteral("Not in the custom collection “%1”"))
                .arg(m_currentCollection);
        return {};
    }

    if (role == Qt::ForegroundRole)
    {
        if (col == ColAction)
        {
            const QColor c = pendingColor(pending(index.row()));
            if (c.isValid())
                return QBrush(c);
        }
        if ((g && g->hidden) || (col == ColStatus && m_hasDevice && r.status.presence == Presence::Absent))
            return QBrush(QApplication::palette().color(QPalette::Disabled, QPalette::Text));
        if (d && col == ColStatus)
            return QBrush(QColor(0xc0, 0x80, 0x20));
        return {};
    }
    if (role == Qt::FontRole && col == ColAction)
    {
        QFont f;
        f.setBold(true);
        return f;
    }
    if (role == Qt::TextAlignmentRole && col == ColSize)
        return QVariant(Qt::AlignRight | Qt::AlignVCenter);

    if (role == Qt::ToolTipRole)
    {
        if (col == ColName || col == ColPath)
            return g ? QStringLiteral("%1\n%2").arg(g->name, g->key) : d->key;
        if (col == ColSystem)
            return EsdeSystems::fullName(g ? g->system : d->system);
        return {};
    }

    if (role == SortRole)
    {
        switch (col)
        {
        case ColName:
            return (g ? (g->sortName.isEmpty() ? g->name : g->sortName) : d->relPath).toLower();
        case ColSize:
            return rowSize(r);
        case ColStatus:
            return m_hasDevice ? static_cast<int>(r.status.presence) * 1000 + (d ? 500 : 0) - r.status.mediaMissing : 0;
        case ColAction:
            return static_cast<int>(pending(index.row()));
        default:
            return data(index, Qt::DisplayRole).toString().toLower();
        }
    }

    if (role != Qt::DisplayRole)
        return {};

    switch (col)
    {
    case ColName:
        return g ? g->name : d->relPath.section(QLatin1Char('/'), -1);
    case ColSystem:
        return g ? g->system : d->system;
    case ColStatus:
        return statusText(r);
    case ColAction:
        switch (pending(index.row()))
        {
        case Pending::Copy:
            return QStringLiteral("+ Copy");
        case Pending::Update:
            return QStringLiteral("~ Update");
        case Pending::Delete:
            return QStringLiteral("- Delete");
        default:
            return QString();
        }
    case ColSize:
        return Format::size(rowSize(r));
    case ColGenre:
        return g ? g->genre : QString();
    case ColDeveloper:
        return g ? g->developer : QString();
    case ColYear:
        return g ? g->releaseYear() : QString();
    case ColPlayers:
        return g ? g->players : QString();
    case ColPath:
        return g ? g->relPath : d->relPath;
    default:
        return {};
    }
}

bool GameTableModel::setData(const QModelIndex& index, const QVariant& value, int role)
{
    if (!index.isValid() || role != Qt::CheckStateRole)
        return false;
    const bool checked = value.toInt() == Qt::Checked;
    if (index.column() == ColCollection && !m_currentCollection.isEmpty())
    {
        setInCurrentCollection({index.row()}, checked);
        return true;
    }
    if (index.column() != ColName || !m_hasDevice)
        return false;
    setChecked({index.row()}, checked);
    return true;
}

Qt::ItemFlags GameTableModel::flags(const QModelIndex& index) const
{
    Qt::ItemFlags f = QAbstractTableModel::flags(index);
    if ((index.column() == ColName && m_hasDevice) || (index.column() == ColCollection && !m_currentCollection.isEmpty()))
        f |= Qt::ItemIsUserCheckable;
    return f;
}

QVariant GameTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation == Qt::Horizontal && role == Qt::ToolTipRole && section == ColCollection)
        return m_currentCollection.isEmpty() ? QString()
                                             : QStringLiteral("Tick a game to put it in the custom collection “%1”. The "
                                                              "collection is saved on the computer and the device when you sync.")
                                                   .arg(m_currentCollection);
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return {};
    switch (section)
    {
    case ColName:
        return QStringLiteral("Name");
    case ColSystem:
        return QStringLiteral("System");
    case ColStatus:
        return QStringLiteral("Device status");
    case ColAction:
        return QStringLiteral("Pending");
    case ColSize:
        return QStringLiteral("Size");
    case ColGenre:
        return QStringLiteral("Genre");
    case ColDeveloper:
        return QStringLiteral("Developer");
    case ColYear:
        return QStringLiteral("Year");
    case ColPlayers:
        return QStringLiteral("Players");
    case ColPath:
        return QStringLiteral("File");
    case ColCollection:
        return QStringLiteral("Include");
    default:
        return {};
    }
}

void GameTableModel::setChecked(const QVector<int>& rows, bool checked)
{
    if (!m_hasDevice || rows.isEmpty())
        return;
    int minRow = INT_MAX, maxRow = -1;
    for (int row : rows)
    {
        if (row < 0 || row >= m_rows.size() || m_rows[row].checked == checked)
            continue;
        m_rows[row].checked = checked;
        minRow = qMin(minRow, row);
        maxRow = qMax(maxRow, row);
    }
    if (maxRow < 0)
        return;
    Q_EMIT dataChanged(index(minRow, 0), index(maxRow, ColCount - 1));
    Q_EMIT checkStatesChanged();
}

void GameTableModel::revertToDevice()
{
    if (!m_hasDevice)
        return;
    for (Row& r : m_rows)
        r.checked = r.deviceOnlyIndex >= 0 || r.status.presence != Presence::Absent;
    if (!m_rows.isEmpty())
        Q_EMIT dataChanged(index(0, 0), index(m_rows.size() - 1, ColCount - 1));
    Q_EMIT checkStatesChanged();
    clearCollectionEdits(m_collectionEdits.keys());
}

QSet<QString> GameTableModel::checkedDesktopKeys() const
{
    QSet<QString> keys;
    for (const Row& r : m_rows)
    {
        if (r.checked && r.gameIndex >= 0)
            keys.insert(m_library->games[r.gameIndex].key);
    }
    return keys;
}

QSet<QString> GameTableModel::checkedDeviceOnlyKeys() const
{
    QSet<QString> keys;
    for (const Row& r : m_rows)
    {
        if (r.checked && r.deviceOnlyIndex >= 0)
            keys.insert(m_deviceOnly[r.deviceOnlyIndex].key);
    }
    return keys;
}

GameTableModel::Summary GameTableModel::summary() const
{
    Summary s;
    s.total = m_rows.size();
    for (int i = 0; i < m_rows.size(); ++i)
    {
        const Row& r = m_rows[i];
        const qint64 size = rowSize(r);
        if (r.checked)
        {
            ++s.checked;
            s.checkedBytes += size;
        }
        if (m_hasDevice && r.status.presence != Presence::Absent)
            ++s.onDevice;
        switch (pending(i))
        {
        case Pending::Copy:
            ++s.copy;
            s.copyBytes += size;
            break;
        case Pending::Update:
            ++s.update;
            break;
        case Pending::Delete:
            ++s.remove;
            s.removeBytes += size;
            break;
        default:
            break;
        }
    }
    return s;
}
