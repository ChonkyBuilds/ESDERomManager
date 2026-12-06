#include "ui/TransferProgressDialog.hpp"

#include "sync/DeviceJob.hpp"
#include "util/Format.hpp"

#include <QCloseEvent>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QThread>
#include <QTime>
#include <QVBoxLayout>

bool TransferProgressDialog::run(QWidget* parent, DeviceJob* job, const QString& title, bool autoCloseOnSuccess)
{
    TransferProgressDialog dlg(parent, job, title, autoCloseOnSuccess);
    dlg.exec();
    return dlg.m_success;
}

TransferProgressDialog::TransferProgressDialog(QWidget* parent, DeviceJob* job, const QString& title, bool autoClose)
    : QDialog(parent)
    , m_job(job)
    , m_autoClose(autoClose)
{
    setWindowTitle(title);
    setModal(true);
    resize(640, 420);

    auto* layout = new QVBoxLayout(this);
    m_current = new QLabel(QStringLiteral("Starting..."), this);
    m_current->setTextFormat(Qt::PlainText);
    m_current->setMinimumWidth(400);
    m_bar = new QProgressBar(this);
    m_bar->setRange(0, 0);
    m_stats = new QLabel(this);
    m_log = new QPlainTextEdit(this);
    m_log->setReadOnly(true);
    m_log->setMaximumBlockCount(5000);
    m_button = new QPushButton(QStringLiteral("Cancel"), this);
    auto* buttons = new QDialogButtonBox(this);
    buttons->addButton(m_button, QDialogButtonBox::RejectRole);
    connect(m_button, &QPushButton::clicked, this, &TransferProgressDialog::reject);

    layout->addWidget(m_current);
    layout->addWidget(m_bar);
    layout->addWidget(m_stats);
    layout->addWidget(m_log, 1);
    layout->addWidget(buttons);

    m_thread = new QThread;
    m_job->moveToThread(m_thread);
    connect(m_thread, &QThread::started, m_job, &DeviceJob::start);
    connect(m_job, &DeviceJob::progressChanged, this, &TransferProgressDialog::onProgress);
    connect(m_job, &DeviceJob::logMessage, this, &TransferProgressDialog::onLog);
    connect(m_job, &DeviceJob::finished, this, &TransferProgressDialog::onFinished);
    // Direct: quit() is thread-safe and must not wait for our event loop.
    connect(m_job, &DeviceJob::finished, m_thread, &QThread::quit, Qt::DirectConnection);
    m_elapsed.start();
    m_thread->start();
}

TransferProgressDialog::~TransferProgressDialog()
{
    if (m_thread)
    {
        m_job->cancel();
        m_thread->quit();
        m_thread->wait();
        delete m_job;
        delete m_thread;
    }
}

void TransferProgressDialog::onProgress(qint64 doneBytes, qint64 totalBytes, int doneItems, int totalItems, const QString& current)
{
    if (!current.isEmpty())
        m_current->setText(current);
    if (totalBytes > 0)
    {
        m_bar->setRange(0, 1000);
        m_bar->setValue(static_cast<int>(qBound(qint64(0), doneBytes * 1000 / totalBytes, qint64(1000))));
    }
    else if (totalItems > 0)
    {
        m_bar->setRange(0, totalItems);
        m_bar->setValue(doneItems);
    }

    const qint64 now = m_elapsed.elapsed();
    m_samples.enqueue({now, doneBytes});
    while (m_samples.size() > 2 && now - m_samples.head().ms > 5000)
        m_samples.dequeue();
    double speed = 0;
    if (m_samples.size() >= 2 && now > m_samples.head().ms)
        speed = (doneBytes - m_samples.head().bytes) * 1000.0 / (now - m_samples.head().ms);

    QStringList parts;
    if (totalItems > 0)
        parts << QStringLiteral("%1 of %2 files").arg(doneItems).arg(totalItems);
    if (totalBytes > 0)
    {
        parts << QStringLiteral("%1 of %2").arg(Format::size(doneBytes), Format::size(totalBytes));
        if (speed > 0)
        {
            parts << Format::speed(speed);
            parts << QStringLiteral("%1 left").arg(Format::duration(static_cast<qint64>((totalBytes - doneBytes) / speed)));
        }
    }
    m_stats->setText(parts.join(QStringLiteral("  ·  ")));
}

void TransferProgressDialog::onLog(const QString& line, int level)
{
    const QString time = QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));
    QString color;
    if (level == DeviceJob::Error)
        color = QStringLiteral("#d83b3b");
    else if (level == DeviceJob::Warning)
        color = QStringLiteral("#c08020");
    const QString escaped = line.toHtmlEscaped();
    m_log->appendHtml(color.isEmpty() ? QStringLiteral("<span>%1&nbsp;&nbsp;%2</span>").arg(time, escaped)
                                      : QStringLiteral("<span style='color:%1'>%2&nbsp;&nbsp;%3</span>").arg(color, time, escaped));
}

void TransferProgressDialog::onFinished(bool success, const QString& summary)
{
    m_done = true;
    m_success = success;
    m_current->setText(summary);
    if (m_bar->maximum() == 0)
        m_bar->setRange(0, 1);
    m_bar->setValue(m_bar->maximum());
    onLog(summary, success ? DeviceJob::Info : DeviceJob::Warning);
    m_button->setText(QStringLiteral("Close"));
    m_button->setEnabled(true);
    m_thread->wait();
    if (success && m_autoClose)
        accept();
}

void TransferProgressDialog::reject()
{
    if (m_done)
    {
        QDialog::reject();
        return;
    }
    m_job->cancel();
    m_button->setEnabled(false);
    m_current->setText(QStringLiteral("Cancelling..."));
}

void TransferProgressDialog::closeEvent(QCloseEvent* event)
{
    if (!m_done)
    {
        reject();
        event->ignore();
        return;
    }
    QDialog::closeEvent(event);
}
