#include "library/RomGrouping.hpp"

#include <QDir>
#include <QHash>
#include <QRegularExpression>

namespace
{
QString parentDir(const QString& relPath)
{
    const int slash = relPath.lastIndexOf(QLatin1Char('/'));
    return slash < 0 ? QString() : relPath.left(slash);
}

QString resolve(const QString& baseDir, QString ref)
{
    ref = ref.trimmed();
    ref.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (ref.isEmpty() || ref.startsWith(QLatin1Char('/')) || ref.contains(QLatin1Char(':')))
        return {};
    const QString joined = baseDir.isEmpty() ? ref : baseDir + QLatin1Char('/') + ref;
    QString clean = QDir::cleanPath(joined);
    if (clean.startsWith(QLatin1String("../")) || clean == QLatin1String(".."))
        return {};
    if (clean.startsWith(QLatin1String("./")))
        clean.remove(0, 2);
    return clean;
}

QString unquote(QString s)
{
    s = s.trimmed();
    if (s.size() >= 2 && s.startsWith(QLatin1Char('"')) && s.endsWith(QLatin1Char('"')))
        return s.mid(1, s.size() - 2);
    return s;
}
} // namespace

namespace RomGrouping
{
QString extension(const QString& path)
{
    const int slash = path.lastIndexOf(QLatin1Char('/'));
    const int dot = path.lastIndexOf(QLatin1Char('.'));
    if (dot <= slash + 1) // no dot, or a dot-file without extension
        return {};
    return path.mid(dot + 1).toLower();
}

QString stem(const QString& path)
{
    const int slash = path.lastIndexOf(QLatin1Char('/'));
    const int dot = path.lastIndexOf(QLatin1Char('.'));
    if (dot <= slash + 1)
        return path;
    return path.left(dot);
}

bool isContainerExtension(const QString& ext)
{
    return ext == QLatin1String("cue") || ext == QLatin1String("m3u") || ext == QLatin1String("gdi") ||
           ext == QLatin1String("ccd") || ext == QLatin1String("mds") || ext == QLatin1String("toc");
}

QStringList parseReferences(const QString& containerRelPath, const QByteArray& content)
{
    QStringList refs;
    const QString base = parentDir(containerRelPath);
    const QString ext = extension(containerRelPath);
    const QString text = QString::fromUtf8(content);
    const QStringList lines = text.split(QRegularExpression(QStringLiteral("[\r\n]+")), Qt::SkipEmptyParts);

    if (ext == QLatin1String("m3u"))
    {
        for (const QString& line : lines)
        {
            const QString t = line.trimmed();
            if (t.isEmpty() || t.startsWith(QLatin1Char('#')))
                continue;
            const QString r = resolve(base, t);
            if (!r.isEmpty())
                refs << r;
        }
    }
    else if (ext == QLatin1String("cue") || ext == QLatin1String("toc"))
    {
        // FILE "Track 01.bin" BINARY   /   FILE track01.bin BINARY
        static const QRegularExpression fileRe(QStringLiteral(R"re(^\s*FILE\s+("([^"]+)"|(\S+))(\s+\S+)?\s*$)re"),
                                               QRegularExpression::CaseInsensitiveOption);
        for (const QString& line : lines)
        {
            const auto m = fileRe.match(line);
            if (!m.hasMatch())
                continue;
            const QString name = m.captured(2).isEmpty() ? m.captured(3) : m.captured(2);
            const QString r = resolve(base, name);
            if (!r.isEmpty())
                refs << r;
        }
    }
    else if (ext == QLatin1String("gdi"))
    {
        // 1 0 4 2352 "track01.bin" 0   (first line: track count)
        static const QRegularExpression trackRe(QStringLiteral(R"re(^\s*\d+\s+\d+\s+\d+\s+\d+\s+("([^"]+)"|(\S+))\s+-?\d+\s*$)re"));
        for (const QString& line : lines)
        {
            const auto m = trackRe.match(line);
            if (!m.hasMatch())
                continue;
            const QString name = m.captured(2).isEmpty() ? unquote(m.captured(3)) : m.captured(2);
            const QString r = resolve(base, name);
            if (!r.isEmpty())
                refs << r;
        }
    }
    else if (ext == QLatin1String("ccd"))
    {
        const QString s = stem(containerRelPath);
        refs << s + QStringLiteral(".img") << s + QStringLiteral(".sub");
    }
    else if (ext == QLatin1String("mds"))
    {
        refs << stem(containerRelPath) + QStringLiteral(".mdf");
    }
    refs.removeDuplicates();
    return refs;
}

bool looksLikeDirectoryGame(const QString& dirName)
{
    if (dirName.startsWith(QLatin1Char('.')))
        return false;
    // ".ps3", ".wiiu", ".m3u"... but not "Vol. 2" or "Mr. Do"
    static const QRegularExpression re(QStringLiteral(R"(\.[A-Za-z][A-Za-z0-9]{1,5}$)"));
    return re.match(dirName).hasMatch();
}

QVector<Group> group(const QVector<File>& files, const QSet<QString>& ignoredExtensions,
                     const std::function<QByteArray(const QString&)>& readFile, const QSet<QString>& gameExtensions)
{
    auto validForSystem = [&gameExtensions](const QString& ext) { return gameExtensions.isEmpty() || gameExtensions.contains(ext); };

    // Case-insensitive lookup so that references written with other casing still match.
    QHash<QString, int> exact;
    QHash<QString, int> folded;
    for (int i = 0; i < files.size(); ++i)
    {
        exact.insert(files[i].relPath, i);
        folded.insert(files[i].relPath.toLower(), i);
    }
    auto lookup = [&](const QString& rel) -> int {
        auto it = exact.constFind(rel);
        if (it != exact.constEnd())
            return it.value();
        auto it2 = folded.constFind(rel.toLower());
        return it2 == folded.constEnd() ? -1 : it2.value();
    };

    // Direct references of every container.
    QHash<int, QVector<int>> refs;
    QVector<bool> referenced(files.size(), false);
    for (int i = 0; i < files.size(); ++i)
    {
        const QString ext = extension(files[i].relPath);
        if (!isContainerExtension(ext) || !validForSystem(ext))
            continue;
        const QByteArray content = readFile ? readFile(files[i].relPath) : QByteArray();
        for (const QString& r : parseReferences(files[i].relPath, content))
        {
            const int j = lookup(r);
            if (j >= 0 && j != i)
            {
                refs[i].append(j);
                referenced[j] = true;
            }
        }
    }

    QVector<Group> groups;
    for (int i = 0; i < files.size(); ++i)
    {
        const File& f = files[i];
        const QString ext = extension(f.relPath);
        if (referenced[i] || f.hidden || ignoredExtensions.contains(ext) || !validForSystem(ext))
            continue;
        Group g;
        g.relPath = f.relPath;
        // Collect transitively (m3u -> cue -> bin).
        QVector<int> stack{i};
        QSet<int> seen;
        while (!stack.isEmpty())
        {
            const int cur = stack.takeLast();
            if (seen.contains(cur))
                continue;
            seen.insert(cur);
            g.members << files[cur].relPath;
            const auto it = refs.constFind(cur);
            if (it != refs.constEnd())
            {
                for (int k = it.value().size() - 1; k >= 0; --k)
                    stack.append(it.value()[k]);
            }
        }
        groups.append(g);
    }
    return groups;
}
} // namespace RomGrouping
