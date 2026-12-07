#pragma once

#include "sync/SyncPlanner.hpp"

#include <QDialog>

// Shows what a sync will do and asks for confirmation.
class SyncPreviewDialog : public QDialog
{
    Q_OBJECT
public:
    SyncPreviewDialog(const SyncPlan& plan, const Library& library, const DeviceState& state,
                      const SyncOptions& options, const QStringList& collections,
                      const QStringList& editedCollections, QWidget* parent = nullptr);
};
