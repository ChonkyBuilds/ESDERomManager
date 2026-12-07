#pragma once

#include "sync/DeviceJob.hpp"
#include "sync/SyncPlanner.hpp"

#include <QMap>
#include <QStringList>

#include <memory>

// Executes a SyncPlan: deletes, pushes ROMs/media, then rewrites gamelists
// and custom collections on the device.
class SyncJob : public DeviceJob
{
    Q_OBJECT
public:
    // `collections` (name -> game keys, merged from both sides) are written to the device, listing only the games on
    // it after the sync, and in full to the desktop's ES-DE collections folder. Other collections are not touched.
    SyncJob(QString serial, std::shared_ptr<const Library> library, DeviceProfile profile, SyncPlan plan,
            SyncOptions options, QMap<QString, QStringList> collections, QObject* parent = nullptr);

protected:
    bool run(QString* summary) override;

private:
    bool runSteps(QString* summary);
    // Restarts ES-DE if it is running, so it loads the new gamelists and collections.
    void restartEsde();
    bool runShellBatches(const QString& prefix, const QStringList& paths, const QString& what);
    void cleanEmptyFolders();
    bool pushFiles(int* failures);
    void syncGamelists();
    bool syncCollections();
    bool writeDesktopCollection(const QString& name, const QStringList& keys, bool* written);

    std::shared_ptr<const Library> m_library;
    DeviceProfile m_profile;
    SyncPlan m_plan;
    SyncOptions m_options;
    QMap<QString, QStringList> m_collections;
    bool m_deviceChanged = false; // something on the device was deleted or written
};
