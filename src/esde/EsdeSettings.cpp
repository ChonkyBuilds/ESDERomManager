#include "esde/EsdeSettings.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

namespace
{
QString xmlUnescape(QString s)
{
    s.replace(QLatin1String("&quot;"), QLatin1String("\""));
    s.replace(QLatin1String("&apos;"), QLatin1String("'"));
    s.replace(QLatin1String("&lt;"), QLatin1String("<"));
    s.replace(QLatin1String("&gt;"), QLatin1String(">"));
    s.replace(QLatin1String("&amp;"), QLatin1String("&"));
    return s;
}

QString xmlEscapeAttr(QString s)
{
    s.replace(QLatin1String("&"), QLatin1String("&amp;"));
    s.replace(QLatin1String("\""), QLatin1String("&quot;"));
    s.replace(QLatin1String("<"), QLatin1String("&lt;"));
    s.replace(QLatin1String(">"), QLatin1String("&gt;"));
    return s;
}

const QRegularExpression& settingRegex()
{
    static const QRegularExpression re(
        QStringLiteral(R"re(<(string|bool|int|float)\s+name="([^"]*)"\s+value="([^"]*)"\s*/>)re"));
    return re;
}
} // namespace

namespace EsdeSettings
{
QHash<QString, QString> parse(const QByteArray& content)
{
    QHash<QString, QString> values;
    const QString text = QString::fromUtf8(content);
    auto it = settingRegex().globalMatch(text);
    while (it.hasNext())
    {
        const auto m = it.next();
        values.insert(xmlUnescape(m.captured(2)), xmlUnescape(m.captured(3)));
    }
    return values;
}

QHash<QString, QString> readFile(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return parse(f.readAll());
}

QByteArray setValue(const QByteArray& content, const QString& type, const QString& name, const QString& value)
{
    QString text = QString::fromUtf8(content);
    const QString element = QStringLiteral("<%1 name=\"%2\" value=\"%3\" />").arg(type, xmlEscapeAttr(name), xmlEscapeAttr(value));
    auto it = settingRegex().globalMatch(text);
    while (it.hasNext())
    {
        const auto m = it.next();
        if (xmlUnescape(m.captured(2)) == name)
        {
            text.replace(m.capturedStart(0), m.capturedLength(0), element);
            return text.toUtf8();
        }
    }
    if (!text.isEmpty() && !text.endsWith(QLatin1Char('\n')))
        text += QLatin1Char('\n');
    text += element + QLatin1Char('\n');
    return text.toUtf8();
}

QString resolvePath(const QString& value, const QString& esdeDir)
{
    QString v = value.trimmed();
    if (v.isEmpty())
        return {};
    if (v.contains(QLatin1String("%ESPATH%")))
    {
        // %ESPATH% is the ES-DE executable folder; the best we can do is the
        // parent of the ES-DE data folder (portable installations).
        v.replace(QLatin1String("%ESPATH%"), QFileInfo(esdeDir).absolutePath());
    }
    if (v.startsWith(QLatin1Char('~')))
        v = QDir::homePath() + v.mid(1);
    return QDir::cleanPath(v);
}
} // namespace EsdeSettings
