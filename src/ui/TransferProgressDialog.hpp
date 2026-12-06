#pragma once

#include <QDialog>
#include <QElapsedTimer>
#include <QQueue>

class DeviceJob;
class QLabel;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QThread;

// Runs a DeviceJob in a worker thread and shows its progress and log.
class TransferProgressDialog : public QDialog
{
    Q_OBJECT
public:
    // Takes ownership of the job. Blocks (modal) until the job finished and
    // the user closed the dialog. Returns the job's success.
    static bool run(QWidget* parent, DeviceJob* job, const QString& title, bool autoCloseOnSuccess = false);

protected:
    void closeEvent(QCloseEvent* event) override;
    void reject() override;

private:
    TransferProgressDialog(QWidget* parent, DeviceJob* job, const QString& title, bool autoClose);
    ~TransferProgressDialog() override;

    void onProgress(qint64 doneBytes, qint64 totalBytes, int doneItems, int totalItems, const QString& current);
    void onLog(const QString& line, int level);
    void onFinished(bool success, const QString& summary);

    DeviceJob* m_job = nullptr;
    QThread* m_thread = nullptr;
    QLabel* m_current = nullptr;
    QLabel* m_stats = nullptr;
    QProgressBar* m_bar = nullptr;
    QPlainTextEdit* m_log = nullptr;
    QPushButton* m_button = nullptr;
    QElapsedTimer m_elapsed;
    struct Sample
    {
        qint64 ms;
        qint64 bytes;
    };
    QQueue<Sample> m_samples;
    bool m_done = false;
    bool m_success = false;
    bool m_autoClose = false;
};
