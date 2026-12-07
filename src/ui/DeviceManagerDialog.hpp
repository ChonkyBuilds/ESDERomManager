#pragma once

#include <QDialog>
#include <QTimer>

class DeviceController;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;

// Wireless debugging: pair, connect, disconnect, choose the active device.
class DeviceManagerDialog : public QDialog
{
    Q_OBJECT
public:
    DeviceManagerDialog(DeviceController* controller, QWidget* parent = nullptr);

private:
    void refreshDevices();
    void refreshMdns();
    void connectTo(const QString& hostPort);
    void pair();
    void disconnectSelected();
    void useSelected();
    void setBusy(bool busy, const QString& message = {});
    void updateServerLabel();

    DeviceController* m_controller;
    QLabel* m_serverLabel = nullptr;
    QTreeWidget* m_devices = nullptr;
    QTreeWidget* m_mdns = nullptr;
    QComboBox* m_connectAddress = nullptr;
    QLineEdit* m_pairAddress = nullptr;
    QLineEdit* m_pairCode = nullptr;
    QLabel* m_status = nullptr;
    QList<QPushButton*> m_actionButtons;
    QTimer m_mdnsTimer;
    bool m_mdnsBusy = false;
    QString m_highlightSerial; // just connected: selected in the list once it shows up
};
