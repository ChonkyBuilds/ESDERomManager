#include "ui/SidebarTree.hpp"

#include "util/Format.hpp"

#include "esde/EsdeSystems.hpp"
#include "ui/GameTableModel.hpp"

#include <QHeaderView>

#include <algorithm>

namespace
{
enum ItemKind
{
    KindAll = 1,
    KindSystem,
    KindCollection,
    KindGroup
};
constexpr int KindRole = Qt::UserRole + 1;
constexpr int NameRole = Qt::UserRole + 2;

struct Counts
{
    int total = 0;
    int checked = 0;
    int onDevice = 0;
};
} // namespace

SidebarTree::SidebarTree(QWidget* parent)
    : QTreeWidget(parent)
{
    setColumnCount(2);
    setHeaderLabels({QStringLiteral("Library"), QStringLiteral("Games")});
    header()->setStretchLastSection(false);
    header()->setSectionResizeMode(0, QHeaderView::Stretch);
    header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setRootIsDecorated(true);
    setUniformRowHeights(true);
    connect(this, &QTreeWidget::itemSelectionChanged, this, [this]() {
        if (!m_updating)
            Q_EMIT filterChanged();
    });
    connect(this, &QTreeWidget::itemChanged, this, &SidebarTree::onItemChanged);
}

void SidebarTree::setGameModel(GameTableModel* model)
{
    m_gameModel = model;
}

void SidebarTree::rebuild()
{
    m_updating = true;
    clear();
    m_allItem = new QTreeWidgetItem(this, {QStringLiteral("All games")});
    m_allItem->setData(0, KindRole, KindAll);
    QFont bold = m_allItem->font(0);
    bold.setBold(true);
    m_allItem->setFont(0, bold);

    m_systemsRoot = new QTreeWidgetItem(this, {QStringLiteral("Systems")});
    m_systemsRoot->setData(0, KindRole, KindGroup);
    m_systemsRoot->setFlags(Qt::ItemIsEnabled);
    m_systemsRoot->setFont(0, bold);
    m_collectionsRoot = new QTreeWidgetItem(this, {QStringLiteral("Custom collections")});
    m_collectionsRoot->setData(0, KindRole, KindGroup);
    m_collectionsRoot->setFlags(Qt::ItemIsEnabled);
    m_collectionsRoot->setFont(0, bold);

    auto lib = m_gameModel ? m_gameModel->library() : nullptr;
    if (lib)
    {
        QVector<const SystemInfo*> systems;
        for (const SystemInfo& s : lib->systems)
            systems << &s;
        std::sort(systems.begin(), systems.end(), [](const SystemInfo* a, const SystemInfo* b) {
            return QString::compare(a->fullName, b->fullName, Qt::CaseInsensitive) < 0;
        });
        for (const SystemInfo* s : systems)
        {
            auto* item = new QTreeWidgetItem(m_systemsRoot, {s->fullName});
            item->setData(0, KindRole, KindSystem);
            item->setData(0, NameRole, s->name);
            item->setToolTip(0, QStringLiteral("%1 (%2)").arg(s->fullName, s->name));
        }
        addCollectionItems();
    }
    m_collectionsRoot->setHidden(m_collectionsRoot->childCount() == 0);
    m_systemsRoot->setExpanded(true);
    m_collectionsRoot->setExpanded(true);
    m_allItem->setSelected(true);
    m_updating = false;
    updateCounts();
    Q_EMIT filterChanged();
}

void SidebarTree::addCollectionItems()
{
    for (auto it = m_gameModel->collections().constBegin(); it != m_gameModel->collections().constEnd(); ++it)
    {
        auto* item = new QTreeWidgetItem(m_collectionsRoot, {it.key()});
        item->setData(0, KindRole, KindCollection);
        item->setData(0, NameRole, it.key());
    }
}

void SidebarTree::updateCollections()
{
    if (!m_gameModel || !m_collectionsRoot)
        return;
    QStringList names;
    for (int i = 0; i < m_collectionsRoot->childCount(); ++i)
        names << m_collectionsRoot->child(i)->data(0, NameRole).toString();
    if (names == m_gameModel->collections().keys())
    {
        updateCounts();
        return;
    }
    // A collection that only exists on the device came or went: rebuild the items, keeping the selection.
    m_updating = true;
    const QString selected = selectedCollection();
    const bool wasSelected = !selected.isEmpty();
    qDeleteAll(m_collectionsRoot->takeChildren());
    addCollectionItems();
    m_collectionsRoot->setHidden(m_collectionsRoot->childCount() == 0);
    bool reselected = false;
    for (int i = 0; i < m_collectionsRoot->childCount(); ++i)
    {
        if (m_collectionsRoot->child(i)->data(0, NameRole).toString() == selected)
        {
            m_collectionsRoot->child(i)->setSelected(true);
            reselected = true;
        }
    }
    if (wasSelected && !reselected && selectedItems().isEmpty())
        m_allItem->setSelected(true);
    m_updating = false;
    updateCounts();
    if (wasSelected && !reselected)
        Q_EMIT filterChanged();
}

void SidebarTree::updateCounts()
{
    if (!m_gameModel || !m_allItem)
        return;
    m_updating = true;
    const bool device = m_gameModel->hasDevice();

    QHash<QString, Counts> systems;
    Counts all;
    for (int row = 0; row < m_gameModel->rowCount(); ++row)
    {
        Counts& c = systems[m_gameModel->system(row)];
        ++c.total;
        ++all.total;
        if (m_gameModel->isChecked(row))
        {
            ++c.checked;
            ++all.checked;
        }
        if (device && m_gameModel->presence(row) != Presence::Absent)
        {
            ++c.onDevice;
            ++all.onDevice;
        }
    }

    auto applyCounts = [device](QTreeWidgetItem* item, const Counts& c, bool checkable) {
        item->setText(1, device ? QStringLiteral("%1 / %2").arg(c.checked).arg(c.total) : QString::number(c.total));
        item->setToolTip(1, device ? QStringLiteral("%1 selected for the device, %2 currently on it, %3 in total")
                                         .arg(c.checked)
                                         .arg(c.onDevice)
                                         .arg(c.total)
                                   : Format::count(c.total, QStringLiteral("game")));
        Qt::ItemFlags flags = Qt::ItemIsEnabled | Qt::ItemIsSelectable;
        if (device && checkable)
        {
            flags |= Qt::ItemIsUserCheckable;
            item->setFlags(flags);
            item->setCheckState(0, c.checked == 0 ? Qt::Unchecked : (c.checked == c.total ? Qt::Checked : Qt::PartiallyChecked));
        }
        else
        {
            item->setFlags(flags);
            item->setData(0, Qt::CheckStateRole, QVariant());
        }
    };

    applyCounts(m_allItem, all, false);
    for (int i = 0; i < m_systemsRoot->childCount(); ++i)
    {
        QTreeWidgetItem* item = m_systemsRoot->child(i);
        applyCounts(item, systems.value(item->data(0, NameRole).toString()), true);
    }

    auto lib = m_gameModel->library();
    if (lib)
    {
        for (int i = 0; i < m_collectionsRoot->childCount(); ++i)
        {
            QTreeWidgetItem* item = m_collectionsRoot->child(i);
            const QStringList keys = m_gameModel->collections().value(item->data(0, NameRole).toString());
            Counts c;
            for (const QString& key : keys)
            {
                const int row = m_gameModel->rowForKey(key);
                if (row < 0)
                    continue;
                ++c.total;
                if (m_gameModel->isChecked(row))
                    ++c.checked;
                if (device && m_gameModel->presence(row) != Presence::Absent)
                    ++c.onDevice;
            }
            applyCounts(item, c, true);
        }
    }
    m_updating = false;
}

QString SidebarTree::systemAt(const QPoint& pos) const
{
    const QTreeWidgetItem* item = itemAt(pos);
    return item && item->data(0, KindRole).toInt() == KindSystem ? item->data(0, NameRole).toString() : QString();
}

QString SidebarTree::collectionAt(const QPoint& pos) const
{
    const QTreeWidgetItem* item = itemAt(pos);
    return item && item->data(0, KindRole).toInt() == KindCollection ? item->data(0, NameRole).toString() : QString();
}

QSet<QString> SidebarTree::selectedSystems() const
{
    QSet<QString> out;
    for (QTreeWidgetItem* item : selectedItems())
    {
        if (item->data(0, KindRole).toInt() == KindSystem)
            out.insert(item->data(0, NameRole).toString());
    }
    return out;
}

QString SidebarTree::selectedCollection() const
{
    for (QTreeWidgetItem* item : selectedItems())
    {
        if (item->data(0, KindRole).toInt() == KindCollection)
            return item->data(0, NameRole).toString();
    }
    return {};
}

void SidebarTree::onItemChanged(QTreeWidgetItem* item, int column)
{
    if (m_updating || column != 0 || !(item->flags() & Qt::ItemIsUserCheckable))
        return;
    const bool checked = item->checkState(0) == Qt::Checked;
    const QString name = item->data(0, NameRole).toString();
    const int kind = item->data(0, KindRole).toInt();
    if (kind == KindSystem)
        Q_EMIT systemCheckRequested(name, checked);
    else if (kind == KindCollection)
        Q_EMIT collectionCheckRequested(name, checked);
}
