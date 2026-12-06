#pragma once

#include <QDialog>
#include <QFuture>
#include <QPixmap>
#include <QTemporaryDir>
#include <QThreadPool>

#include <atomic>
#include <functional>
#include <memory>

class QLabel;
class QPushButton;

// Device media pulled for previews. The copies live in a temporary folder that is removed with this object, so when
// the app closes.
class MediaPreviewCache
{
public:
    MediaPreviewCache();
    ~MediaPreviewCache();
    MediaPreviewCache(const MediaPreviewCache&) = delete;
    MediaPreviewCache& operator=(const MediaPreviewCache&) = delete;

    // Empty when the folder cannot be created.
    QString dir();
    QThreadPool* pool()
    {
        return &m_pool;
    }
    // Set when the cache is going away: pulls stop at their next packet.
    std::shared_ptr<const std::atomic_bool> closing() const
    {
        return m_closing;
    }

private:
    std::unique_ptr<QTemporaryDir> m_dir;
    QThreadPool m_pool;
    std::shared_ptr<std::atomic_bool> m_closing;
};

struct MediaCompareRequest
{
    QString title;      // game and media type
    QString localPath;  // the desktop file
    QString serial;     // empty: no device
    QString remotePath; // empty: not on the device
    qint64 remoteSize = -1;
    QString deviceKey;        // DeviceState key of remotePath
    QString targetRemotePath; // where the desktop version goes on the device
    QString targetKey;        // its DeviceState key
};

// The desktop and device versions of one media file side by side. Images are shown; videos and other files get a
// button that opens them in the system's default app. Either version can replace the other.
class MediaCompareDialog : public QDialog
{
    Q_OBJECT
public:
    MediaCompareDialog(const MediaCompareRequest& request, MediaPreviewCache* cache, QWidget* parent = nullptr);
    ~MediaCompareDialog() override;
    void reject() override; // refused while a copy runs

    struct PullResult
    {
        QString path;
        QString error;
        int identical = -1; // 1 same bytes, 0 different, -1 not compared
    };

Q_SIGNALS:
    // The device's copy was replaced by the desktop version. oldKey is empty when the device had none.
    void deviceMediaReplaced(const QString& oldKey, const QString& newKey, qint64 size);
    // The desktop file was replaced by the device version, possibly under another extension.
    void desktopMediaReplaced(const QString& newLocalPath, qint64 size);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct Side
    {
        QLabel* view = nullptr;
        QLabel* info = nullptr;
        QPushButton* open = nullptr;
        QPushButton* sync = nullptr;
        QString path;
        QPixmap pixmap;
    };
    QWidget* createSide(Side& side, const QString& heading);
    void showFile(Side& side, const QString& path, const QString& displayName = {});
    void showMessage(Side& side, const QString& message);
    void updatePixmap(Side& side);
    void startPull(MediaPreviewCache* cache);
    void pullFinished();
    void syncToDevice();
    void syncToDesktop();
    struct CopyResult
    {
        bool copied = false;
        QString message; // why it failed, or a problem after copying
    };
    // Runs a copy in the preview pool, then done() in the GUI thread.
    void runCopy(const QString& status, std::function<CopyResult()> work, std::function<void(const CopyResult&)> done);
    void updateSyncButtons();

    MediaCompareRequest m_request;
    Side m_local;
    Side m_device;
    QLabel* m_status = nullptr;
    QPushButton* m_close = nullptr;
    MediaPreviewCache* m_cache = nullptr;
    QFuture<PullResult> m_future;
    bool m_pulling = false;
    bool m_copying = false;
    int m_identical = -1;
};
