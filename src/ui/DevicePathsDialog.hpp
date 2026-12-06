#pragma once

#include "sync/DeviceState.hpp"

#include <QDialog>

class QLabel;
class QLineEdit;
class QPushButton;

// Where ES-DE, the ROMs and the media live on the device.
class DevicePathsDialog : public QDialog
{
    Q_OBJECT
public:
    DevicePathsDialog(const QString& serial, const DeviceProfile& profile, QWidget* parent = nullptr);

    DeviceProfile profile() const;
    void accept() override;

    struct Detection
    {
        QString esdeDir;
        QString romDir;
        QString mediaDir;
        QString message;
    };
    // Looks for ES-DE on the device and reads its es_settings.xml (blocking).
    static Detection detect(const QString& serial);

private:
    void runDetection();

    QString m_serial;
    DeviceProfile m_profile;
    QLineEdit* m_esde = nullptr;
    QLineEdit* m_roms = nullptr;
    QLineEdit* m_media = nullptr;
    QLabel* m_status = nullptr;
    QPushButton* m_detect = nullptr;
};
