#pragma once

#include <QSet>
#include <QTreeWidget>

class GameTableModel;

// Systems and custom collections. Selecting filters the game list; the
// check boxes tick/untick every game of a system or collection.
class SidebarTree : public QTreeWidget
{
    Q_OBJECT
public:
    explicit SidebarTree(QWidget* parent = nullptr);

    void setGameModel(GameTableModel* model); // not setModel(), which would hide QTreeWidget::setModel
    void rebuild();      // after the library changed
    void updateCounts(); // after check states / device status changed
    void updateCollections(); // after the model's collections changed (a device's own collections appear)

    QSet<QString> selectedSystems() const;
    QString selectedCollection() const;
    // The system of the item at a viewport position, or empty when it is not a system.
    QString systemAt(const QPoint& pos) const;
    QString collectionAt(const QPoint& pos) const;

Q_SIGNALS:
    void filterChanged();
    void systemCheckRequested(const QString& system, bool checked);
    void collectionCheckRequested(const QString& collection, bool checked);

private:
    void onItemChanged(QTreeWidgetItem* item, int column);
    void addCollectionItems();

    GameTableModel* m_gameModel = nullptr;
    QTreeWidgetItem* m_allItem = nullptr;
    QTreeWidgetItem* m_systemsRoot = nullptr;
    QTreeWidgetItem* m_collectionsRoot = nullptr;
    bool m_updating = false;
};
