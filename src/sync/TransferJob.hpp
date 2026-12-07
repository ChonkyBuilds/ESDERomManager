#pragma once

#include "sync/DeviceJob.hpp"

#include <QStringList>

// Copies files/folders between the computer and the device, or moves and copies them on the device (file manager).
class TransferJob : public DeviceJob
{
    Q_OBJECT
public:
    enum Direction
    {
        Upload,       // local sources -> remote folder
        Download,     // remote sources -> local folder
        CopyOnDevice, // remote sources -> remote folder
        MoveOnDevice
    };

    TransferJob(QString serial, Direction direction, QStringList sources, QString destination, QObject* parent = nullptr);

    // Why the device paths can't be copied or moved into destDir (a system folder such as /proc, whose files can
    // block forever when read, or a folder into itself), or empty when they can.
    static QString checkOnDevice(const QStringList& sources, const QString& destDir);

protected:
    bool run(QString* summary) override;

private:
    bool upload(QString* summary);
    bool download(QString* summary);
    bool onDevice(QString* summary, bool move);

    Direction m_direction;
    QStringList m_sources;
    QString m_destination;
};
