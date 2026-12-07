#pragma once

#include "library/Library.hpp"

#include <QMainWindow>
#include <QTimer>

#include <memory>

class AppsWidget;
class BusyDialog;
class DeviceController;
class FileManagerWidget;
class GameDetailsPanel;
class GameFilterProxy;
class GameTableModel;
class MediaPreviewCache;
class QAction;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QTableView;
class QTabWidget;
class SidebarTree;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    MainWindow();
    ~MainWindow() override;

    // Call once after show(): asks for the library folders if needed, scans
    // the library and starts adb.
    void startup();
    // Device (adb serial) to select automatically as soon as it is online.
    void setPreferredDevice(const QString& serial)
    {
        m_preferredDevice = serial;
    }

protected:
    void closeEvent(QCloseEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void buildUi();
    void buildMenus();
    void scanLibrary();
    void applyDeviceStateToModel();
    void onDevicesChanged();
    void onCurrentDeviceChanged();
    void onProfileNeeded();
    void editDeviceFolders();
    void openDeviceManager();
    void openSettings();
    void openLibrarySetup();
    void startSync();
    // Applies the pending change of these games only; every other game is left as is.
    void startScopedSync(const QSet<QString>& keys);
    // `onlyCollection`: write just this custom collection (whatever the Sync settings say) instead of all of them.
    void runSync(const QSet<QString>* scope, const QString& onlyCollection = {});
    // Re-reads the desktop's custom collections after a sync wrote them.
    void reloadDesktopCollections();
    void updateCollectionColumn();
    void setInCurrentCollection(const QVector<int>& sourceRows, bool in);
    void scheduleSummary();
    void updateSummary();
    void updateFilter();
    void updateDetails();
    void updateActions();
    void setChecked(const QVector<int>& sourceRows, bool checked);
    void toggleSelected();
    QVector<int> selectedSourceRows() const;
    void showTableMenu(const QPoint& pos);
    void showSidebarMenu(const QPoint& pos);
    void showCollectionMenu(const QString& name, const QPoint& pos);
    void showHeaderMenu(const QPoint& pos);
    void showAbout();
    void compareMedia(int sourceRow, int mediaIndex);
    void replaceDesktopMedia(const QString& gameKey, int mediaIndex, const QString& newLocalPath, qint64 size);
    void selectGame(const QString& key);

    DeviceController* m_device = nullptr;
    std::shared_ptr<const Library> m_library;
    bool m_scanningLibrary = false;
    bool m_resetSelectionOnNextState = true;
    QString m_preferredDevice;

    GameTableModel* m_model = nullptr;
    GameFilterProxy* m_proxy = nullptr;
    QTableView* m_table = nullptr;
    SidebarTree* m_sidebar = nullptr;
    GameDetailsPanel* m_details = nullptr;
    BusyDialog* m_busyDialog = nullptr; // while connecting to and reading the device
    std::unique_ptr<MediaPreviewCache> m_previewCache; // device media pulled for the compare dialog
    QTabWidget* m_tabs = nullptr;
    FileManagerWidget* m_files = nullptr;
    AppsWidget* m_apps = nullptr;

    QComboBox* m_deviceCombo = nullptr;
    QLineEdit* m_search = nullptr;
    QComboBox* m_statusFilter = nullptr;
    QCheckBox* m_showHidden = nullptr;
    QLabel* m_emptyHint = nullptr;

    QAction* m_rescanAction = nullptr;
    QAction* m_libraryAction = nullptr;
    QAction* m_devicesAction = nullptr;
    QAction* m_deviceFoldersAction = nullptr;
    QAction* m_refreshDeviceAction = nullptr;
    QAction* m_syncAction = nullptr;
    QAction* m_settingsAction = nullptr;
    QAction* m_checkSelectedAction = nullptr;
    QAction* m_uncheckSelectedAction = nullptr;
    QAction* m_checkVisibleAction = nullptr;
    QAction* m_uncheckVisibleAction = nullptr;
    QAction* m_revertAction = nullptr;

    QLabel* m_statusText = nullptr;
    QLabel* m_deviceText = nullptr;
    QLabel* m_pendingText = nullptr;
    QProgressBar* m_busy = nullptr;
    QTimer m_summaryTimer;
};
