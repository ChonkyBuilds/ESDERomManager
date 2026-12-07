#pragma once

#include <QDialog>
#include <QMap>

class QCheckBox;
class QLineEdit;

class SettingsDialog : public QDialog
{
    Q_OBJECT
public:
    explicit SettingsDialog(QWidget* parent = nullptr);

    void accept() override;

    // Downloads Google's platform-tools into the app data folder; returns the
    // adb path or an empty string.
    static QString downloadPlatformTools(QWidget* parent);

private:
    QMap<QString, QCheckBox*> m_mediaTypes;
    QCheckBox* m_gamelists = nullptr;
    QCheckBox* m_collections = nullptr;
    QCheckBox* m_enableCollections = nullptr;
    QCheckBox* m_playStats = nullptr;
    QCheckBox* m_restartEsde = nullptr;
    QCheckBox* m_cleanFolders = nullptr;
    QCheckBox* m_orphanMedia = nullptr;
    QLineEdit* m_ignored = nullptr;
    QLineEdit* m_excluded = nullptr;
    QLineEdit* m_adb = nullptr;
};
