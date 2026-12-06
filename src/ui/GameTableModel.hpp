#pragma once

#include "library/Library.hpp"
#include "sync/DeviceState.hpp"

#include <QAbstractTableModel>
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

Q_SIGNALS:
    void checkStatesChanged();

private:
    struct Row
    {
        int gameIndex = -1;
        int deviceOnlyIndex = -1;
        bool checked = false;
        GameDeviceStatus status;
    };
    void rebuildRows();
    QString statusText(const Row& row) const;
    qint64 rowSize(const Row& row) const;

    std::shared_ptr<const Library> m_library;
    QVector<DeviceOnlyItem> m_deviceOnly;
    QVector<Row> m_rows;
    QHash<QString, int> m_rowByKey;
    DeviceState m_state;
    QSet<QString> m_mediaTypes;
    bool m_hasDevice = false;
};
