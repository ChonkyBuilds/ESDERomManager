#include "util/ShellQuote.hpp"

namespace Shell
{
QString quote(const QString& value)
{
    QString out;
    out.reserve(value.size() + 2);
    out += QLatin1Char('\'');
    for (const QChar c : value)
    {
        if (c == QLatin1Char('\''))
            out += QStringLiteral("'\\''");
        else
            out += c;
    }
    out += QLatin1Char('\'');
    return out;
}

QStringList batchCommands(const QString& prefix, const QStringList& args, int maxLength)
{
    QStringList commands;
    QString current;
    int currentBytes = 0;
    for (const QString& arg : args)
    {
        const QString quoted = quote(arg);
        const int bytes = quoted.toUtf8().size() + 1;
        if (!current.isEmpty() && currentBytes + bytes > maxLength)
        {
            commands << current;
            current.clear();
        }
        if (current.isEmpty())
        {
            current = prefix;
            currentBytes = prefix.toUtf8().size();
        }
        current += QLatin1Char(' ') + quoted;
        currentBytes += bytes;
    }
    if (!current.isEmpty())
        commands << current;
    return commands;
}
} // namespace Shell
