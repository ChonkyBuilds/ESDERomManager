#include "sync/DeviceJob.hpp"

DeviceJob::DeviceJob(QString serial, QObject* parent)
    : QObject(parent)
    , m_serial(std::move(serial))
{
}

void DeviceJob::start()
{
    m_lastEmit.start();
    QString summary;
    bool ok = false;
    try
    {
        ok = run(&summary);
    }
    catch (const std::exception& e)
    {
        error(QStringLiteral("Unexpected error: %1").arg(QString::fromLocal8Bit(e.what())));
        summary = QStringLiteral("Failed");
    }
    emitProgress(true);
    Q_EMIT finished(ok, summary);
}

void DeviceJob::setTotals(qint64 bytes, int items)
{
    m_totalBytes = bytes;
    m_totalItems = items;
    emitProgress(true);
}

void DeviceJob::addBytes(qint64 bytes)
{
    m_doneBytes += bytes;
    emitProgress();
}

void DeviceJob::itemDone()
{
    ++m_doneItems;
    emitProgress();
}

void DeviceJob::setCurrent(const QString& current)
{
    m_current = current;
    emitProgress();
}

void DeviceJob::emitProgress(bool force)
{
    if (!force && m_lastEmit.isValid() && m_lastEmit.elapsed() < 100)
        return;
    m_lastEmit.restart();
    Q_EMIT progressChanged(m_doneBytes, m_totalBytes, m_doneItems, m_totalItems, m_current);
}
