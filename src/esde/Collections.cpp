#include "esde/Collections.hpp"

#include <QDir>
#include <QFile>
#include <QSet>

namespace Collections
{
QStringList parse(const QByteArray& content, const QString& romDir)
{
    QStringList keys;
    QString root = QDir::fromNativeSeparators(romDir);
    if (!root.isEmpty() && !root.endsWith(QLatin1Char('/')))
        root += QLatin1Char('/');
    const QStringList lines = QString::fromUtf8(content).split(QLatin1Char('\n'));
    for (QString line : lines)
    {
        line = line.trimmed();
        if (line.isEmpty())
            continue;
        line = QDir::fromNativeSeparators(line);
        QString key;
        if (line.startsWith(QLatin1String("%ROMPATH%/")))
            key = line.mid(10);
        else if (!root.isEmpty() && line.startsWith(root, Qt::CaseInsensitive))
            key = line.mid(root.size());
        else
            continue;
        while (key.startsWith(QLatin1Char('/')))
            key.remove(0, 1);
        if (key.contains(QLatin1Char('/')) && !keys.contains(key))
            keys << key;
    }
    return keys;
}

QByteArray serialize(const QStringList& gameKeys)
{
    QByteArray out;
    for (const QString& key : gameKeys)
        out += "%ROMPATH%/" + key.toUtf8() + '\n';
    return out;
}

QString nameFromFileName(const QString& fileName)
{
    if (!fileName.startsWith(QLatin1String("custom-")) || !fileName.endsWith(QLatin1String(".cfg")))
        return {};
    return fileName.mid(7, fileName.size() - 7 - 4);
}

QString fileNameFromName(const QString& name)
{
    return QStringLiteral("custom-%1.cfg").arg(name);
}

QMap<QString, QStringList> loadFolder(const QString& collectionsDir, const QString& romDir)
{
    QMap<QString, QStringList> result;
    QDir dir(collectionsDir);
    const QStringList files = dir.entryList({QStringLiteral("custom-*.cfg")}, QDir::Files);
    for (const QString& f : files)
    {
        QFile file(dir.filePath(f));
        if (!file.open(QIODevice::ReadOnly))
            continue;
        result.insert(nameFromFileName(f), parse(file.readAll(), romDir));
    }
    return result;
}

QStringList merge(const QStringList& desktop, const QStringList& device)
{
    QStringList out = desktop;
    QSet<QString> seen(desktop.begin(), desktop.end());
    for (const QString& key : device)
    {
        if (!seen.contains(key))
        {
            seen.insert(key);
            out << key;
        }
    }
    return out;
}

QMap<QString, QStringList> mergeAll(const QMap<QString, QStringList>& desktop, const QMap<QString, QStringList>& device)
{
    QMap<QString, QStringList> out = desktop;
    for (auto it = device.constBegin(); it != device.constEnd(); ++it)
        out[it.key()] = merge(desktop.value(it.key()), it.value());
    return out;
}
} // namespace Collections
