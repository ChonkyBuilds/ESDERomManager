#pragma once

#include "sync/DeviceJob.hpp"

#include <QStringList>

// Copies files/folders between the computer and the device (file manager).
class TransferJob : public DeviceJob
{
    Q_OBJECT
public:
    enum Direction
    {
        Upload,  // local sources -> remote folder
        Download // remote sources -> local folder
    };

    TransferJob(QString serial, Direction direction, QStringList sources, QString destination, QObject* parent = nullptr);

protected:
    bool run(QString* summary) override;

private:
    bool upload(QString* summary);
    bool download(QString* summary);

    Direction m_direction;
    QStringList m_sources;
    QString m_destination;
};
