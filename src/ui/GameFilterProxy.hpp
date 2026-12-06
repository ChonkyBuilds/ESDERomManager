#pragma once

#include <QSet>
#include <QSortFilterProxyModel>

class GameTableModel;

class GameFilterProxy : public QSortFilterProxyModel
{
    Q_OBJECT
public:
    enum StatusFilter
    {
        AllGames,
        OnDevice,
        NotOnDevice,
        PendingChanges,
        Checked,
        DeviceOnly,
        MissingMedia
    };

    explicit GameFilterProxy(QObject* parent = nullptr);

    void setGameModel(GameTableModel* model);
    void setSystems(const QSet<QString>& systems); // empty: all
    void setCollection(const QString& name, const QSet<QString>& keys); // empty name: no filter
    void setText(const QString& text);
    void setStatusFilter(StatusFilter filter);
    void setShowHidden(bool show);
    void refilter();

    QVector<int> sourceRowsInView() const;

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;
    bool lessThan(const QModelIndex& left, const QModelIndex& right) const override;

private:
    GameTableModel* m_model = nullptr;
    QSet<QString> m_systems;
    QString m_collection;
    QSet<QString> m_collectionKeys;
    QString m_text;
    StatusFilter m_status = AllGames;
    bool m_showHidden = true;
};
