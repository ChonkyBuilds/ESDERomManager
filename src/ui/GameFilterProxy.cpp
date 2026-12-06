#include "ui/GameFilterProxy.hpp"

#include "ui/GameTableModel.hpp"

GameFilterProxy::GameFilterProxy(QObject* parent)
    : QSortFilterProxyModel(parent)
{
    // Filtering is refreshed explicitly so that rows do not vanish while the
    // user is ticking them (e.g. in the "pending changes" view).
    setDynamicSortFilter(false);
    setSortRole(GameTableModel::SortRole);
}

void GameFilterProxy::setGameModel(GameTableModel* model)
{
    m_model = model;
    setSourceModel(model);
}

void GameFilterProxy::setSystems(const QSet<QString>& systems)
{
    m_systems = systems;
    refilter();
}

void GameFilterProxy::setCollection(const QString& name, const QSet<QString>& keys)
{
    m_collection = name;
    m_collectionKeys = keys;
    refilter();
}

void GameFilterProxy::setText(const QString& text)
{
    m_text = text.trimmed();
    refilter();
}

void GameFilterProxy::setStatusFilter(StatusFilter filter)
{
    m_status = filter;
    refilter();
}

void GameFilterProxy::setShowHidden(bool show)
{
    m_showHidden = show;
    refilter();
}

void GameFilterProxy::refilter()
{
    invalidateRowsFilter();
    if (sortColumn() >= 0)
        sort(sortColumn(), sortOrder());
}

QVector<int> GameFilterProxy::sourceRowsInView() const
{
    QVector<int> rows;
    rows.reserve(rowCount());
    for (int i = 0; i < rowCount(); ++i)
        rows << mapToSource(index(i, 0)).row();
    return rows;
}

bool GameFilterProxy::filterAcceptsRow(int sourceRow, const QModelIndex&) const
{
    if (!m_model)
        return true;
    if (!m_systems.isEmpty() && !m_systems.contains(m_model->system(sourceRow)))
        return false;
    if (!m_collection.isEmpty() && !m_collectionKeys.contains(m_model->key(sourceRow)))
        return false;
    if (!m_showHidden && m_model->isHidden(sourceRow))
        return false;

    const bool device = m_model->hasDevice();
    switch (m_status)
    {
    case OnDevice:
        if (!device || m_model->presence(sourceRow) == Presence::Absent)
            return false;
        break;
    case NotOnDevice:
        if (device && m_model->presence(sourceRow) != Presence::Absent)
            return false;
        break;
    case PendingChanges:
        if (m_model->pending(sourceRow) == GameTableModel::Pending::None)
            return false;
        break;
    case Checked:
        if (!m_model->isChecked(sourceRow))
            return false;
        break;
    case DeviceOnly:
        if (!m_model->isDeviceOnly(sourceRow))
            return false;
        break;
    case MissingMedia:
        if (m_model->isDeviceOnly(sourceRow) || m_model->status(sourceRow).mediaMissing == 0 ||
            m_model->presence(sourceRow) == Presence::Absent)
            return false;
        break;
    default:
        break;
    }

    if (!m_text.isEmpty())
    {
        if (m_model->displayName(sourceRow).contains(m_text, Qt::CaseInsensitive))
            return true;
        if (m_model->key(sourceRow).contains(m_text, Qt::CaseInsensitive))
            return true;
        if (const Game* g = m_model->game(sourceRow))
        {
            if (g->developer.contains(m_text, Qt::CaseInsensitive) || g->genre.contains(m_text, Qt::CaseInsensitive))
                return true;
        }
        return false;
    }
    return true;
}

bool GameFilterProxy::lessThan(const QModelIndex& left, const QModelIndex& right) const
{
    const QVariant l = left.data(GameTableModel::SortRole);
    const QVariant r = right.data(GameTableModel::SortRole);
    if (l.typeId() == QMetaType::QString)
        return QString::compare(l.toString(), r.toString(), Qt::CaseInsensitive) < 0;
    return QVariant::compare(l, r) == QPartialOrdering::Less;
}
