#include "ui/BusyDialog.hpp"

#include <QCloseEvent>
#include <QHBoxLayout>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QPainter>
#include <QVBoxLayout>

namespace
{
constexpr int kSpokes = 12;
constexpr int kMinVisibleMs = 500;
} // namespace

Spinner::Spinner(QWidget* parent)
    : QWidget(parent)
{
    m_timer.setInterval(80);
    connect(&m_timer, &QTimer::timeout, this, [this]() {
        m_step = (m_step + 1) % kSpokes;
        update();
    });
}

QSize Spinner::sizeHint() const
{
    return QSize(48, 48);
}

void Spinner::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    m_timer.start();
}

void Spinner::hideEvent(QHideEvent* event)
{
    QWidget::hideEvent(event);
    m_timer.stop();
}

void Spinner::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal side = qMin(width(), height());
    p.translate(width() / 2.0, height() / 2.0);
    p.scale(side / 100.0, side / 100.0);
    // The active colour even when the dialog is not the active window: the inactive highlight can be nearly invisible.
    QColor color = palette().color(QPalette::Active, QPalette::Highlight);
    for (int i = 0; i < kSpokes; ++i)
    {
        // The spoke at m_step is the head; the ones behind it fade out.
        const int age = (m_step - i + kSpokes) % kSpokes;
        color.setAlphaF(1.0f - 0.85f * float(age) / kSpokes);
        p.setPen(QPen(color, 9, Qt::SolidLine, Qt::RoundCap));
        p.save();
        p.rotate(i * 360.0 / kSpokes);
        p.drawLine(QPointF(0, -24), QPointF(0, -42));
        p.restore();
    }
}

BusyDialog::BusyDialog(QWidget* parent)
    : QDialog(parent, Qt::Dialog | Qt::CustomizeWindowHint | Qt::WindowTitleHint)
{
    setWindowTitle(QStringLiteral("Please wait"));
    setModal(true);

    m_spinner = new Spinner(this);
    m_text = new QLabel(this);
    QFont f = m_text->font();
    f.setBold(true);
    m_text->setFont(f);
    m_detail = new QLabel(this);

    auto* texts = new QVBoxLayout;
    texts->addStretch();
    texts->addWidget(m_text);
    texts->addWidget(m_detail);
    texts->addStretch();
    auto* top = new QHBoxLayout;
    top->setSpacing(16);
    top->addWidget(m_spinner);
    top->addLayout(texts, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &BusyDialog::requestCancel);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 20, 20, 16);
    layout->addLayout(top);
    layout->addWidget(buttons);
    setMinimumWidth(360);

    m_hideTimer.setSingleShot(true);
    connect(&m_hideTimer, &QTimer::timeout, this, &QWidget::hide);
}

void BusyDialog::setBusy(bool busy, const QString& text, const QString& detail)
{
    m_busy = busy;
    m_text->setText(text);
    m_detail->setText(detail);
    m_detail->setVisible(!detail.isEmpty());
    if (!busy)
    {
        const qint64 shownFor = isVisible() ? m_shown.elapsed() : kMinVisibleMs;
        if (m_cancelled || shownFor >= kMinVisibleMs)
            hide();
        else if (!m_hideTimer.isActive())
            m_hideTimer.start(int(kMinVisibleMs - shownFor));
        m_cancelled = false;
        return;
    }
    m_hideTimer.stop();
    layout()->activate(); // the nested text layout otherwise reports its old size until the next event loop pass
    if (isVisible())
    {
        // Grow to fit longer text (such as a long device name), but don't shrink, so the dialog doesn't jump around.
        const QSize hint = sizeHint();
        resize(qMax(width(), hint.width()), qMax(height(), hint.height()));
    }
    else
    {
        adjustSize();
        show();
        m_shown.start();
    }
}

void BusyDialog::requestCancel()
{
    if (!m_busy)
        return;
    m_cancelled = true;
    Q_EMIT cancelRequested();
}

void BusyDialog::reject()
{
    requestCancel();
}

void BusyDialog::closeEvent(QCloseEvent* event)
{
    // The user closing the window (Alt+F4) cancels. A close from QApplication::quit() must succeed, so it is
    // accepted; not through QDialog::closeEvent, whose reject() would only cancel.
    if (m_busy && event->spontaneous())
    {
        event->ignore();
        requestCancel();
        return;
    }
    m_hideTimer.stop();
    event->accept();
}
