#pragma once

#include <QWidget>

class DeviceController;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;

// Install APKs / split-APK bundles (button or drag & drop), list and
// uninstall apps.
class AppsWidget : public QWidget
{
    Q_OBJECT
public:
    explicit AppsWidget(DeviceController* controller, QWidget* parent = nullptr);

    void install(const QStringList& files);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void refresh();
    void uninstallSelected();
    void applyFilter();
    void updateActions();

    DeviceController* m_controller;
    QString m_serial;
    QTreeWidget* m_list = nullptr;
    QLineEdit* m_filter = nullptr;
    QCheckBox* m_system = nullptr;
    QPushButton* m_install = nullptr;
    QPushButton* m_uninstall = nullptr;
    QPushButton* m_refresh = nullptr;
    QLabel* m_status = nullptr;
    int m_request = 0;
};
