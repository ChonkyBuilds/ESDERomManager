#pragma once

#include <QDialog>
#include <QFuture>
#include <QPixmap>
#include <QTemporaryDir>
#include <QThreadPool>

#include <atomic>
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
};

// The desktop and device versions of one media file side by side. Images are shown; videos and other files get a
// button that opens them in the system's default app.
class MediaCompareDialog : public QDialog
{
    Q_OBJECT
public:
    MediaCompareDialog(const MediaCompareRequest& request, MediaPreviewCache* cache, QWidget* parent = nullptr);
    ~MediaCompareDialog() override;

    struct PullResult
    {
        QString path;
        QString error;
        int identical = -1; // 1 same bytes, 0 different, -1 not compared
    };

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct Side
    {
        QLabel* view = nullptr;
        QLabel* info = nullptr;
        QPushButton* open = nullptr;
        QString path;
        QPixmap pixmap;
    };
    QWidget* createSide(Side& side, const QString& heading);
    void showFile(Side& side, const QString& path, const QString& displayName = {});
    void showMessage(Side& side, const QString& message);
    void updatePixmap(Side& side);
    void startPull(MediaPreviewCache* cache);
    void pullFinished();

    MediaCompareRequest m_request;
    Side m_local;
    Side m_device;
    QLabel* m_status = nullptr;
    QFuture<PullResult> m_future;
};
