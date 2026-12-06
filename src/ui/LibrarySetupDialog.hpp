#pragma once

#include <QDialog>

class QLabel;
class QLineEdit;

// Picks the desktop ROM folder, ES-DE data folder and (optionally) media folder.
class LibrarySetupDialog : public QDialog
{
    Q_OBJECT
public:
    explicit LibrarySetupDialog(QWidget* parent = nullptr);

    void accept() override;

private:
    void browse(QLineEdit* edit, const QString& title);
    void onEsdeChanged();
    void validate();

    QLineEdit* m_esde = nullptr;
    QLineEdit* m_roms = nullptr;
    QLineEdit* m_media = nullptr;
    QLabel* m_hint = nullptr;
};
