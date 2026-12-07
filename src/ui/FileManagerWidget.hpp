#pragma once

#include "adb/AdbTypes.hpp"

#include <QHash>
#include <QSet>
#include <QStringList>
#include <QWidget>

class DeviceController;
class QLabel;
class QModelIndex;
class QStandardItem;
class QLineEdit;
class QSortFilterProxyModel;
class QStandardItemModel;
class QToolButton;
class QTreeView;
class QAction;

// Browse the device file system as a tree (folders are listed lazily when
// expanded); upload (also by drag and drop or pasting files copied on the
// computer), download, rename, delete and create folders, and move or copy
// items on the device (dragging, or Ctrl+C and Ctrl+V).
class FileManagerWidget : public QWidget
{
    Q_OBJECT
public:
    explicit FileManagerWidget(DeviceController* controller, QWidget* parent = nullptr);

    void navigate(const QString& path, bool addToHistory = true);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void onDeviceChanged();
    void refresh();
    void goUp();
    void goBack();
    void uploadFiles();
    void uploadFolder();
    void upload(const QStringList& localPaths, const QString& remoteDir);
    void download();
    void newFolder();
    void renameSelected();
    void deleteSelected();
    void copySelected();
    void paste();
    // Moves or copies device items into destDir, behind the progress dialog, and lists the changed folders again.
    void transferOnDevice(const QStringList& paths, const QString& destDir, bool move);
    // Lists again the folders that held changed items, outermost first.
    void reloadDirs(QStringList dirs);
    void showContextMenu(const QPoint& pos);
    void updateActions();
    void populateShortcuts();
    QStringList selectedRemotePaths() const;

    // Lists the tree's root folder (m_path once it succeeds).
    void loadRoot(const QString& path);
    // Lists the children of an expanded folder item.
    void loadFolder(QStandardItem* item);
    void populate(QStandardItem* parent, const QString& dir, const QVector<RemoteEntry>& entries);
    // Lists a folder again if it is shown, keeping its open subfolders open.
    void reloadDir(const QString& path);
    // reloadDir() and expands the folder, so the result of an operation is visible.
    void revealDir(const QString& path);
    void collectExpanded(QStandardItem* parent, QSet<QString>* out) const;
    QStandardItem* itemForPath(const QString& path) const;
    QStandardItem* itemAt(const QModelIndex& proxyIndex) const;
    // Where uploads and new folders go: the selected folder, the folder of the
    // selected file, or the root.
    QString targetDir() const;
    // Where a drop at a viewport position goes: the folder under it, the folder of the file under it, or the root.
    QString dropTargetDir(const QPoint& pos) const;
    // Tints the row of the folder a drop would go to; nothing for the root or an empty path.
    void setDropHighlight(const QString& dir);
    // Fits Size, Modified and Permissions to their contents and gives Name the
    // rest, until the user resizes a column.
    void fitColumns();

    DeviceController* m_controller;
    QString m_serial;
    QString m_path;
    QStringList m_history;
    QLineEdit* m_pathEdit = nullptr;
    QTreeView* m_view = nullptr;
    QStandardItemModel* m_model = nullptr;
    QSortFilterProxyModel* m_proxy = nullptr;
    QLabel* m_status = nullptr;
    QToolButton* m_places = nullptr;
    QAction* m_backAction = nullptr;
    QAction* m_upAction = nullptr;
    QAction* m_refreshAction = nullptr;
    QAction* m_uploadFilesAction = nullptr;
    QAction* m_uploadFolderAction = nullptr;
    QAction* m_downloadAction = nullptr;
    QAction* m_newFolderAction = nullptr;
    QAction* m_renameAction = nullptr;
    QAction* m_deleteAction = nullptr;
    QAction* m_copyAction = nullptr;
    QAction* m_pasteAction = nullptr;
    QString m_dropHighlight;
    int m_nextToken = 0;
    int m_rootToken = 0;
    QHash<QString, int> m_loadTokens; // folder path -> latest listing request
    QSet<QString> m_pendingExpand;    // folders to expand again once listed
    bool m_userSizedColumns = false;
    bool m_fittingColumns = false;
};
