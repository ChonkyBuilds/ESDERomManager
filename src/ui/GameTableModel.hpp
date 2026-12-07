#pragma once

#include "library/Library.hpp"
#include "sync/DeviceState.hpp"

#include <QAbstractTableModel>
#include <QHash>
#include <QMap>
#include <QSet>

#include <memory>

// Rows: every desktop game, followed by device-only items when a device is
// scanned. The check state is the desired state on the device.
class GameTableModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Column
    {
        ColName,
        ColSystem,
        ColStatus,
        ColAction,
        ColSize,
        ColGenre,
        ColDeveloper,
        ColYear,
        ColPlayers,
        ColPath,
        ColCollection, // last, so that saved header states still fit; MainWindow shows it next to the name
        ColCount
    };
    enum Role
    {
        SortRole = Qt::UserRole + 1,
        KeyRole
    };
    enum class Pending
    {
        None,
        Copy,
        Update,
        Delete
    };
    struct Summary
    {
        int total = 0;
        int checked = 0;
        qint64 checkedBytes = 0;
        int onDevice = 0;
        int copy = 0;
        qint64 copyBytes = 0;
        int update = 0;
        int remove = 0;
        qint64 removeBytes = 0;
    };

    explicit GameTableModel(QObject* parent = nullptr);

    void setLibrary(std::shared_ptr<const Library> library);
    // Swaps in a library with the same games (new collections, say) and keeps the ticks and device status.
    void replaceLibrary(std::shared_ptr<const Library> library);
    std::shared_ptr<const Library> library() const
    {
        return m_library;
    }
    // Rebuilds statuses; check states are reset to "what is on the device".
    void setDeviceState(const DeviceState& state, const QSet<QString>& mediaTypes, const QSet<QString>& ignoredExtensions);
    void clearDevice();
    bool hasDevice() const
    {
        return m_hasDevice;
    }
    // Recomputes media status after the synced media types changed, keeping checks.
    void setMediaTypes(const QSet<QString>& mediaTypes);
    const DeviceState& deviceState() const
    {
        return m_state;
    }
    // Media types that are synced to the device.
    const QSet<QString>& mediaTypes() const
    {
        return m_mediaTypes;
    }

    int rowCount(const QModelIndex& parent = {}) const override;
    int columnCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    bool setData(const QModelIndex& index, const QVariant& value, int role) override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

    bool isDeviceOnly(int row) const
    {
        return m_rows[row].deviceOnlyIndex >= 0;
    }
    const Game* game(int row) const;
    const DeviceOnlyItem* deviceOnlyItem(int row) const;
    QString system(int row) const;
    QString key(int row) const;
    QString displayName(int row) const;
    bool isChecked(int row) const
    {
        return m_rows[row].checked;
    }
    bool isHidden(int row) const;
    Presence presence(int row) const;
    const GameDeviceStatus& status(int row) const
    {
        return m_rows[row].status;
    }
    Pending pending(int row) const;
    int rowForKey(const QString& key) const;

    void setChecked(const QVector<int>& rows, bool checked);
    void revertToDevice();

    QSet<QString> checkedDesktopKeys() const;
    QSet<QString> checkedDeviceOnlyKeys() const;
    const QVector<DeviceOnlyItem>& deviceOnlyItems() const
    {
        return m_deviceOnly;
    }
    Summary summary() const;

    // Custom collections: the desktop's, merged with the device's while a device is scanned, with the user's edits
    // applied. The edits survive rescans until they are synced or reverted.
    const QMap<QString, QStringList>& collections() const
    {
        return m_collections;
    }
    QStringList collectionsOf(const QString& key) const;
    bool isInCollection(int row, const QString& name) const;
    // The collection edited in the ColCollection ("Include") column: the one selected in the sidebar, or empty.
    const QString& currentCollection() const
    {
        return m_currentCollection;
    }
    void setCurrentCollection(const QString& name);
    void setInCurrentCollection(const QVector<int>& rows, bool in);
    // Collections whose games differ from the merged lists because of the user's edits.
    QStringList editedCollections() const;
    void clearCollectionEdits(const QStringList& names);

Q_SIGNALS:
    void checkStatesChanged();
    void collectionsChanged();

private:
    struct Row
    {
        int gameIndex = -1;
        int deviceOnlyIndex = -1;
        bool checked = false;
        GameDeviceStatus status;
    };
    void rebuildRows();
    void rebuildCollections();
    void applyCollectionEdits(const QString& name);
    QString statusText(const Row& row) const;
    qint64 rowSize(const Row& row) const;

    std::shared_ptr<const Library> m_library;
    QVector<DeviceOnlyItem> m_deviceOnly;
    QVector<Row> m_rows;
    QHash<QString, int> m_rowByKey;
    DeviceState m_state;
    QSet<QString> m_mediaTypes;
    bool m_hasDevice = false;

    struct CollectionEdit
    {
        QStringList added;     // not in the merged list
        QSet<QString> removed; // in the merged list
    };
    QMap<QString, QStringList> m_baseCollections; // merged, without edits
    QMap<QString, CollectionEdit> m_collectionEdits;
    QMap<QString, QStringList> m_collections;     // with edits
    QHash<QString, QSet<QString>> m_collectionSets;
    QString m_currentCollection;
};
