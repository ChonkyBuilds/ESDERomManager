#pragma once

#include <QDialog>
#include <QElapsedTimer>
#include <QTimer>

class QLabel;

// A spinning wheel for waits of unknown length.
class Spinner : public QWidget
{
    Q_OBJECT
public:
    explicit Spinner(QWidget* parent = nullptr);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    QTimer m_timer;
    int m_step = 0;
};

// Modal "please wait" dialog with a Cancel button. It appears at once and stays up for a short minimum time, so
// even a quick operation is seen rather than flickering past.
class BusyDialog : public QDialog
{
    Q_OBJECT
public:
    explicit BusyDialog(QWidget* parent = nullptr);

    void setBusy(bool busy, const QString& text = {}, const QString& detail = {});
    void reject() override; // Escape: same as Cancel

Q_SIGNALS:
    // Cancel, Escape or the user closing the window. The owner stops the work and calls setBusy(false).
    void cancelRequested();

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void requestCancel();

    Spinner* m_spinner = nullptr;
    QLabel* m_text = nullptr;
    QLabel* m_detail = nullptr;
    QTimer m_hideTimer;
    QElapsedTimer m_shown;
    bool m_busy = false;
    bool m_cancelled = false; // hide at once, without the minimum time
};
