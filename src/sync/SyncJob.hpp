#pragma once

#include "sync/DeviceJob.hpp"
#include "sync/SyncPlanner.hpp"

#include <memory>

// Executes a SyncPlan: deletes, pushes ROMs/media, then rewrites gamelists
// and custom collections on the device.
class SyncJob : public DeviceJob
{
    Q_OBJECT
public:
    SyncJob(QString serial, std::shared_ptr<const Library> library, DeviceProfile profile, SyncPlan plan,
            SyncOptions options, QObject* parent = nullptr);

protected:
    bool run(QString* summary) override;

private:
    bool runShellBatches(const QString& prefix, const QStringList& paths, const QString& what);
    void cleanEmptyFolders();
    bool pushFiles(int* failures);
    void syncGamelists();
    void syncCollections();

    std::shared_ptr<const Library> m_library;
    DeviceProfile m_profile;
    SyncPlan m_plan;
    SyncOptions m_options;
};
