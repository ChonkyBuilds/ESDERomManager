#include "ui/LibrarySetupDialog.hpp"

#include "app/AppSettings.hpp"
#include "library/LibraryScanner.hpp"

#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

#include <functional>

namespace
{
QWidget* withBrowse(QWidget* parent, QLineEdit* edit, const std::function<void()>& onBrowse)
{
    auto* w = new QWidget(parent);
    auto* l = new QHBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->addWidget(edit, 1);
    auto* b = new QPushButton(QStringLiteral("Browse..."), w);
    QObject::connect(b, &QPushButton::clicked, w, onBrowse);
    l->addWidget(b);
    return w;
}
} // namespace

LibrarySetupDialog::LibrarySetupDialog(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Desktop library"));
    resize(640, 0);
    auto* layout = new QVBoxLayout(this);

    auto* intro = new QLabel(QStringLiteral(
        "Choose your ES-DE data folder (the one containing <i>gamelists</i>, <i>downloaded_media</i> and "
        "<i>collections</i>) and your ROM folder (one sub folder per system, as created by ES-DE)."), this);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    m_esde = new QLineEdit(AppSettings::esdeDir(), this);
    m_roms = new QLineEdit(AppSettings::romDir(), this);
    m_media = new QLineEdit(AppSettings::mediaDirOverride(), this);
    m_media->setPlaceholderText(QStringLiteral("Automatic (ES-DE setting or <ES-DE>/downloaded_media)"));

    auto* form = new QFormLayout;
    form->addRow(QStringLiteral("ES-DE folder:"), withBrowse(this, m_esde, [this]() { browse(m_esde, QStringLiteral("ES-DE folder")); }));
    form->addRow(QStringLiteral("ROM folder:"), withBrowse(this, m_roms, [this]() { browse(m_roms, QStringLiteral("ROM folder")); }));
    form->addRow(QStringLiteral("Media folder:"), withBrowse(this, m_media, [this]() { browse(m_media, QStringLiteral("Media folder")); }));
    layout->addLayout(form);

    m_hint = new QLabel(this);
    m_hint->setWordWrap(true);
    layout->addWidget(m_hint);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &LibrarySetupDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &LibrarySetupDialog::reject);
    layout->addWidget(buttons);

    connect(m_esde, &QLineEdit::editingFinished, this, &LibrarySetupDialog::onEsdeChanged);
    connect(m_esde, &QLineEdit::textChanged, this, &LibrarySetupDialog::validate);
    connect(m_roms, &QLineEdit::textChanged, this, &LibrarySetupDialog::validate);
    connect(m_media, &QLineEdit::textChanged, this, &LibrarySetupDialog::validate);
    validate();
}

void LibrarySetupDialog::browse(QLineEdit* edit, const QString& title)
{
    const QString start = edit->text().isEmpty() ? QDir::homePath() : edit->text();
    const QString dir = QFileDialog::getExistingDirectory(this, title, start);
    if (dir.isEmpty())
        return;
    edit->setText(QDir::toNativeSeparators(dir));
    if (edit == m_esde)
        onEsdeChanged();
}

void LibrarySetupDialog::onEsdeChanged()
{
    const QString esde = QDir::fromNativeSeparators(m_esde->text().trimmed());
    if (esde.isEmpty() || !QFileInfo(esde).isDir())
        return;
    if (m_roms->text().trimmed().isEmpty())
    {
        const QString rom = LibraryScanner::configuredRomDir(esde);
        if (!rom.isEmpty() && QFileInfo(rom).isDir())
            m_roms->setText(QDir::toNativeSeparators(rom));
    }
    validate();
}

void LibrarySetupDialog::validate()
{
    QStringList notes;
    const QString esde = QDir::fromNativeSeparators(m_esde->text().trimmed());
    const QString roms = QDir::fromNativeSeparators(m_roms->text().trimmed());
    if (!esde.isEmpty())
    {
        if (!QFileInfo(esde).isDir())
            notes << QStringLiteral("The ES-DE folder does not exist.");
        else if (!QFileInfo(esde + QStringLiteral("/gamelists")).isDir())
            notes << QStringLiteral("No <i>gamelists</i> folder found in the ES-DE folder; games will have no metadata.");
        else
        {
            const QString media = m_media->text().trimmed().isEmpty() ? LibraryScanner::defaultMediaDir(esde)
                                                                      : QDir::fromNativeSeparators(m_media->text().trimmed());
            notes << QStringLiteral("Media: %1%2").arg(QDir::toNativeSeparators(media).toHtmlEscaped(),
                                                       QFileInfo(media).isDir() ? QString() : QStringLiteral(" (not found)"));
        }
    }
    if (!roms.isEmpty() && !QFileInfo(roms).isDir())
        notes << QStringLiteral("The ROM folder does not exist.");
    m_hint->setText(notes.join(QStringLiteral("<br>")));
}

void LibrarySetupDialog::accept()
{
    const QString esde = QDir::fromNativeSeparators(m_esde->text().trimmed());
    const QString roms = QDir::fromNativeSeparators(m_roms->text().trimmed());
    if (roms.isEmpty() || !QFileInfo(roms).isDir())
    {
        QMessageBox::warning(this, windowTitle(), QStringLiteral("Please choose an existing ROM folder."));
        return;
    }
    if (esde.isEmpty() || !QFileInfo(esde).isDir())
    {
        QMessageBox::warning(this, windowTitle(), QStringLiteral("Please choose an existing ES-DE folder."));
        return;
    }
    AppSettings::setEsdeDir(esde);
    AppSettings::setRomDir(roms);
    AppSettings::setMediaDirOverride(QDir::fromNativeSeparators(m_media->text().trimmed()));
    QDialog::accept();
}
