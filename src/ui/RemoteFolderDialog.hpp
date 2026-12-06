#pragma once

#include <QDialog>

class QLabel;
class QLineEdit;
class QListWidget;

// Simple folder picker for the device file system.
class RemoteFolderDialog : public QDialog
{
    Q_OBJECT
public:
    RemoteFolderDialog(const QString& serial, const QString& startPath, QWidget* parent = nullptr);

    QString selectedPath() const;
    static QString getFolder(QWidget* parent, const QString& serial, const QString& title, const QString& startPath);

private:
    void navigate(const QString& path);
    void goUp();
    void makeFolder();

    QString m_serial;
    QString m_path;
    QLineEdit* m_pathEdit = nullptr;
    QListWidget* m_list = nullptr;
    QLabel* m_status = nullptr;
};
