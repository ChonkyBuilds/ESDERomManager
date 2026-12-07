#include "ui/DeviceManagerDialog.hpp"

#include "adb/AdbClient.hpp"
#include "app/AppSettings.hpp"
#include "ui/DeviceController.hpp"
#include "ui/SettingsDialog.hpp"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrent>

namespace
{
struct OpResult
{
    bool ok = false;
    QString message;
};
} // namespace

DeviceManagerDialog::DeviceManagerDialog(DeviceController* controller, QWidget* parent)
    : QDialog(parent)
    , m_controller(controller)
{
    setWindowTitle(QStringLiteral("Devices"));
    resize(760, 620);
    auto* layout = new QVBoxLayout(this);

    // adb status
    auto* serverRow = new QHBoxLayout;
    m_serverLabel = new QLabel(this);
    m_serverLabel->setWordWrap(true);
    auto* downloadAdb = new QPushButton(QStringLiteral("Get adb..."), this);
    downloadAdb->setToolTip(QStringLiteral("Download Android platform-tools from Google"));
    connect(downloadAdb, &QPushButton::clicked, this, [this]() {
        const QString adb = SettingsDialog::downloadPlatformTools(this);
        if (!adb.isEmpty())
            m_controller->setAdbPath(QDir::fromNativeSeparators(adb));
        updateServerLabel();
    });
    serverRow->addWidget(m_serverLabel, 1);
    serverRow->addWidget(downloadAdb);
    layout->addLayout(serverRow);

    // Connected devices
    auto* devBox = new QGroupBox(QStringLiteral("Connected devices"), this);
    auto* devLayout = new QVBoxLayout(devBox);
    m_devices = new QTreeWidget(devBox);
    m_devices->setHeaderLabels({QStringLiteral("Device"), QStringLiteral("Serial"), QStringLiteral("State"), QStringLiteral("Connection")});
    m_devices->setRootIsDecorated(false);
    m_devices->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_devices->setMinimumHeight(110);
    devLayout->addWidget(m_devices);
    auto* devButtons = new QHBoxLayout;
    auto* useBtn = new QPushButton(QStringLiteral("Use this device"), devBox);
    auto* disconnectBtn = new QPushButton(QStringLiteral("Disconnect"), devBox);
    devButtons->addWidget(useBtn);
    devButtons->addWidget(disconnectBtn);
    devButtons->addStretch();
    devLayout->addLayout(devButtons);
    layout->addWidget(devBox);
    connect(useBtn, &QPushButton::clicked, this, &DeviceManagerDialog::useSelected);
    connect(m_devices, &QTreeWidget::itemDoubleClicked, this, &DeviceManagerDialog::useSelected);
    connect(disconnectBtn, &QPushButton::clicked, this, &DeviceManagerDialog::disconnectSelected);

    // Pair
    auto* pairBox = new QGroupBox(QStringLiteral("1. Pair a new device (once per device)"), this);
    auto* pairLayout = new QVBoxLayout(pairBox);
    auto* pairHelp = new QLabel(QStringLiteral(
        "On the device: <b>Settings › Developer options › Wireless debugging › Pair device with pairing code</b>. "
        "Enter the IP address &amp; port and the 6-digit code shown there."), pairBox);
    pairHelp->setWordWrap(true);
    pairLayout->addWidget(pairHelp);
    auto* pairRow = new QHBoxLayout;
    m_pairAddress = new QLineEdit(pairBox);
    m_pairAddress->setPlaceholderText(QStringLiteral("192.168.1.20:37123"));
    m_pairCode = new QLineEdit(pairBox);
    m_pairCode->setPlaceholderText(QStringLiteral("123456"));
    m_pairCode->setMaximumWidth(110);
    auto* pairBtn = new QPushButton(QStringLiteral("Pair"), pairBox);
    pairRow->addWidget(new QLabel(QStringLiteral("Address:"), pairBox));
    pairRow->addWidget(m_pairAddress, 2);
    pairRow->addWidget(new QLabel(QStringLiteral("Code:"), pairBox));
    pairRow->addWidget(m_pairCode);
    pairRow->addWidget(pairBtn);
    pairLayout->addLayout(pairRow);
    layout->addWidget(pairBox);
    connect(pairBtn, &QPushButton::clicked, this, &DeviceManagerDialog::pair);
    connect(m_pairCode, &QLineEdit::returnPressed, this, &DeviceManagerDialog::pair);

    // Connect
    auto* connBox = new QGroupBox(QStringLiteral("2. Connect"), this);
    auto* connLayout = new QVBoxLayout(connBox);
    auto* connHelp = new QLabel(QStringLiteral(
        "Use the IP address &amp; port shown on the <b>Wireless debugging</b> screen (not the pairing port). "
        "Paired devices on the same network usually appear below and can be connected with a double-click."), connBox);
    connHelp->setWordWrap(true);
    connLayout->addWidget(connHelp);
    auto* connRow = new QHBoxLayout;
    m_connectAddress = new QComboBox(connBox);
    m_connectAddress->setEditable(true);
    m_connectAddress->addItems(AppSettings::recentConnections());
    m_connectAddress->setCurrentText(QString());
    m_connectAddress->lineEdit()->setPlaceholderText(QStringLiteral("192.168.1.20:41235"));
    auto* connectBtn = new QPushButton(QStringLiteral("Connect"), connBox);
    connRow->addWidget(new QLabel(QStringLiteral("Address:"), connBox));
    connRow->addWidget(m_connectAddress, 1);
    connRow->addWidget(connectBtn);
    connLayout->addLayout(connRow);

    m_mdns = new QTreeWidget(connBox);
    m_mdns->setHeaderLabels({QStringLiteral("Discovered on the network"), QStringLiteral("Type"), QStringLiteral("Address")});
    m_mdns->setRootIsDecorated(false);
    m_mdns->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_mdns->setMinimumHeight(90);
    connLayout->addWidget(m_mdns);
    layout->addWidget(connBox, 1);
    connect(connectBtn, &QPushButton::clicked, this, [this]() { connectTo(m_connectAddress->currentText().trimmed()); });
    connect(m_connectAddress->lineEdit(), &QLineEdit::returnPressed, this,
            [this]() { connectTo(m_connectAddress->currentText().trimmed()); });
    connect(m_mdns, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item) {
        const QString address = item->text(2);
        if (item->data(0, Qt::UserRole).toBool()) // pairing service
        {
            m_pairAddress->setText(address);
            m_pairCode->setFocus();
        }
        else
        {
            connectTo(address);
        }
    });

    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_status);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    m_actionButtons = {useBtn, disconnectBtn, pairBtn, connectBtn};

    connect(m_controller, &DeviceController::devicesChanged, this, &DeviceManagerDialog::refreshDevices);
    connect(m_controller, &DeviceController::serverStatusChanged, this, &DeviceManagerDialog::updateServerLabel);
    connect(&m_mdnsTimer, &QTimer::timeout, this, &DeviceManagerDialog::refreshMdns);
    m_mdnsTimer.start(3000);
    refreshDevices();
    refreshMdns();
    updateServerLabel();
}

void DeviceManagerDialog::updateServerLabel()
{
    const QString adb = m_controller->adbPath();
    if (m_controller->isServerRunning())
        m_serverLabel->setText(QStringLiteral("<span style='color:#2e9d4f'>●</span> adb server running%1")
                                   .arg(adb.isEmpty() ? QString() : QStringLiteral(" — %1").arg(adb.toHtmlEscaped())));
    else if (adb.isEmpty())
        m_serverLabel->setText(QStringLiteral("<span style='color:#d83b3b'>●</span> adb was not found. Install Android "
                                              "platform-tools, set its path in Settings, or click <i>Get adb</i>."));
    else
        m_serverLabel->setText(QStringLiteral("<span style='color:#d83b3b'>●</span> adb server not running (%1)").arg(adb.toHtmlEscaped()));
}

void DeviceManagerDialog::refreshDevices()
{
    QString selected = m_devices->currentItem() ? m_devices->currentItem()->text(1) : m_controller->currentSerial();
    for (const AdbDevice& d : m_controller->devices())
    {
        if (!m_highlightSerial.isEmpty() && d.serial == m_highlightSerial)
        {
            selected = m_highlightSerial;
            m_highlightSerial.clear();
            break;
        }
    }
    m_devices->clear();
    for (const AdbDevice& d : m_controller->devices())
    {
        auto* item = new QTreeWidgetItem(m_devices, {d.model.isEmpty() ? d.serial : QString(d.model).replace(QLatin1Char('_'), QLatin1Char(' ')),
                                                     d.serial, d.state, d.isNetwork() ? QStringLiteral("Wi-Fi") : QStringLiteral("USB")});
        if (d.serial == m_controller->currentSerial())
        {
            QFont f = item->font(0);
            f.setBold(true);
            for (int c = 0; c < 4; ++c)
                item->setFont(c, f);
            item->setToolTip(0, QStringLiteral("Active device"));
        }
        if (d.state == QLatin1String("unauthorized"))
            item->setToolTip(2, QStringLiteral("Accept the debugging prompt on the device."));
        if (d.serial == selected)
            m_devices->setCurrentItem(item);
    }
    updateServerLabel();
}

void DeviceManagerDialog::refreshMdns()
{
    if (m_mdnsBusy || !m_controller->isServerRunning())
        return;
    m_mdnsBusy = true;
    auto* watcher = new QFutureWatcher<QVector<MdnsService>>(this);
    connect(watcher, &QFutureWatcher<QVector<MdnsService>>::finished, this, [this, watcher]() {
        const QVector<MdnsService> services = watcher->result();
        watcher->deleteLater();
        m_mdnsBusy = false;
        const QString selected = m_mdns->currentItem() ? m_mdns->currentItem()->text(2) : QString();
        m_mdns->clear();
        for (const MdnsService& s : services)
        {
            const bool pairing = s.isPairing();
            auto* item = new QTreeWidgetItem(m_mdns, {s.name, pairing ? QStringLiteral("Pairing") : QStringLiteral("Connect"), s.address});
            item->setData(0, Qt::UserRole, pairing);
            item->setToolTip(0, pairing ? QStringLiteral("Double-click to fill in the pairing address")
                                        : QStringLiteral("Double-click to connect"));
            if (s.address == selected)
                m_mdns->setCurrentItem(item);
        }
    });
    watcher->setFuture(QtConcurrent::run([]() {
        QVector<MdnsService> services;
        AdbClient::mdnsServices(&services, nullptr);
        return services;
    }));
}

void DeviceManagerDialog::setBusy(bool busy, const QString& message)
{
    for (QPushButton* b : m_actionButtons)
        b->setEnabled(!busy);
    if (!message.isEmpty())
        m_status->setText(message);
    if (busy)
        setCursor(Qt::BusyCursor);
    else
        unsetCursor();
}

void DeviceManagerDialog::connectTo(const QString& hostPortIn)
{
    QString hostPort = hostPortIn.trimmed();
    if (hostPort.isEmpty())
        return;
    if (!hostPort.contains(QLatin1Char(':')))
        hostPort += QStringLiteral(":5555");
    setBusy(true, QStringLiteral("Connecting to %1...").arg(hostPort));
    auto* watcher = new QFutureWatcher<OpResult>(this);
    connect(watcher, &QFutureWatcher<OpResult>::finished, this, [this, watcher, hostPort]() {
        const OpResult r = watcher->result();
        watcher->deleteLater();
        setBusy(false, r.message);
        if (r.ok)
        {
            AppSettings::addRecentConnection(hostPort);
            m_connectAddress->clear();
            m_connectAddress->addItems(AppSettings::recentConnections());
            // The device isn't used until the user picks it; select it so that is one click.
            m_highlightSerial = hostPort;
            refreshDevices();
            m_status->setText(r.message + QStringLiteral("\nClick Use this device to work with it."));
        }
    });
    watcher->setFuture(QtConcurrent::run([hostPort]() {
        OpResult r;
        r.ok = AdbClient::connectDevice(hostPort, &r.message);
        return r;
    }));
}

void DeviceManagerDialog::pair()
{
    const QString address = m_pairAddress->text().trimmed();
    const QString code = m_pairCode->text().trimmed();
    if (address.isEmpty() || code.isEmpty())
    {
        m_status->setText(QStringLiteral("Enter the pairing address and code shown on the device."));
        return;
    }
    setBusy(true, QStringLiteral("Pairing with %1...").arg(address));
    auto* watcher = new QFutureWatcher<OpResult>(this);
    connect(watcher, &QFutureWatcher<OpResult>::finished, this, [this, watcher, address]() {
        const OpResult r = watcher->result();
        watcher->deleteLater();
        setBusy(false, r.message);
        if (r.ok)
        {
            m_pairCode->clear();
            // The connect port differs from the pairing port; suggest the host.
            const QString host = address.section(QLatin1Char(':'), 0, 0);
            m_connectAddress->setCurrentText(host + QLatin1Char(':'));
            m_connectAddress->setFocus();
            m_status->setText(r.message + QStringLiteral("\nNow enter the port shown on the Wireless debugging screen and click Connect "
                                                         "(the device may also connect by itself within a few seconds)."));
        }
    });
    watcher->setFuture(QtConcurrent::run([address, code]() {
        OpResult r;
        r.ok = AdbClient::pair(address, code, &r.message);
        return r;
    }));
}

void DeviceManagerDialog::disconnectSelected()
{
    QTreeWidgetItem* item = m_devices->currentItem();
    if (!item)
        return;
    const QString serial = item->text(1);
    setBusy(true, QStringLiteral("Disconnecting %1...").arg(serial));
    auto* watcher = new QFutureWatcher<OpResult>(this);
    connect(watcher, &QFutureWatcher<OpResult>::finished, this, [this, watcher]() {
        const OpResult r = watcher->result();
        watcher->deleteLater();
        setBusy(false, r.message);
    });
    watcher->setFuture(QtConcurrent::run([serial]() {
        OpResult r;
        r.ok = AdbClient::disconnectDevice(serial, &r.message);
        return r;
    }));
}

void DeviceManagerDialog::useSelected()
{
    QTreeWidgetItem* item = m_devices->currentItem();
    if (!item)
        return;
    if (item->text(2) != QLatin1String("device"))
    {
        m_status->setText(QStringLiteral("This device is %1 and cannot be used yet.").arg(item->text(2)));
        return;
    }
    m_controller->setCurrentSerial(item->text(1));
    accept();
}
