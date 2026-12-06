#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QString>

#include <atomic>

// Base class for long-running device operations. Lives in a worker thread:
// call start() through a queued connection (e.g. QThread::started).
class DeviceJob : public QObject
{
    Q_OBJECT
public:
    enum LogLevel
    {
        Info,
        Warning,
        Error
    };

    explicit DeviceJob(QString serial, QObject* parent = nullptr);

    // Thread-safe.
    void cancel()
    {
        m_cancel = true;
    }
    bool isCancelled() const
    {
        return m_cancel.load();
    }

public Q_SLOTS:
    void start();

Q_SIGNALS:
    void progressChanged(qint64 doneBytes, qint64 totalBytes, int doneItems, int totalItems, const QString& current);
    void logMessage(const QString& line, int level);
    void finished(bool success, const QString& summary);

protected:
    // Returns success; the summary is reported with finished().
    virtual bool run(QString* summary) = 0;

    void setTotals(qint64 bytes, int items);
    void addBytes(qint64 bytes);
    void itemDone();
    void setCurrent(const QString& current);
    void emitProgress(bool force = false);
    void info(const QString& line)
    {
        Q_EMIT logMessage(line, Info);
    }
    void warn(const QString& line)
    {
        Q_EMIT logMessage(line, Warning);
    }
    void error(const QString& line)
    {
        Q_EMIT logMessage(line, Error);
    }

    QString m_serial;
    std::atomic<bool> m_cancel{false};

private:
    qint64 m_doneBytes = 0;
    qint64 m_totalBytes = 0;
    int m_doneItems = 0;
    int m_totalItems = 0;
    QString m_current;
    QElapsedTimer m_lastEmit;
};
