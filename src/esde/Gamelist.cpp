#include "esde/Gamelist.hpp"

#include <QFile>
#include <QRegularExpression>
#include <QXmlStreamReader>

namespace
{
const QString kWrapper = QStringLiteral("erm_document_root");

QString escapeText(const QString& s)
{
    QString out;
    out.reserve(s.size());
    for (const QChar c : s)
    {
        switch (c.unicode())
        {
        case '&':
            out += QLatin1String("&amp;");
            break;
        case '<':
            out += QLatin1String("&lt;");
            break;
        case '>':
            out += QLatin1String("&gt;");
            break;
        default:
            out += c;
        }
    }
    return out;
}

QString escapeAttr(const QString& s)
{
    QString out = escapeText(s);
    out.replace(QLatin1Char('"'), QLatin1String("&quot;"));
    return out;
}

XmlNode readElement(QXmlStreamReader& xml)
{
    XmlNode node;
    node.name = xml.name().toString();
    for (const auto& a : xml.attributes())
        node.attributes.append({a.qualifiedName().toString(), a.value().toString()});
    QString text;
    while (!xml.atEnd())
    {
        xml.readNext();
        if (xml.isStartElement())
            node.children.append(readElement(xml));
        else if (xml.isCharacters())
            text += xml.text();
        else if (xml.isEndElement())
            break;
    }
    if (node.children.isEmpty())
        node.text = text;
    else if (!text.trimmed().isEmpty())
        node.text = text.trimmed();
    return node;
}

void writeElement(QString& out, const XmlNode& node, int depth)
{
    const QString indent(depth, QLatin1Char('\t'));
    out += indent + QLatin1Char('<') + node.name;
    for (const auto& a : node.attributes)
        out += QStringLiteral(" %1=\"%2\"").arg(a.first, escapeAttr(a.second));
    if (node.children.isEmpty())
    {
        if (node.text.isEmpty())
        {
            out += QLatin1String(" />\n");
            return;
        }
        out += QLatin1Char('>') + escapeText(node.text) + QLatin1String("</") + node.name + QLatin1String(">\n");
        return;
    }
    out += QLatin1String(">\n");
    for (const XmlNode& c : node.children)
        writeElement(out, c, depth + 1);
    out += indent + QLatin1String("</") + node.name + QLatin1String(">\n");
}
} // namespace

// ----------------------------------------------------------------------------

const XmlNode* XmlNode::child(const QString& childName) const
{
    for (const XmlNode& c : children)
    {
        if (c.name == childName)
            return &c;
    }
    return nullptr;
}

XmlNode* XmlNode::child(const QString& childName)
{
    for (XmlNode& c : children)
    {
        if (c.name == childName)
            return &c;
    }
    return nullptr;
}

QString XmlNode::childText(const QString& childName) const
{
    const XmlNode* c = child(childName);
    return c ? c->text : QString();
}

void XmlNode::setChildText(const QString& childName, const QString& value)
{
    if (XmlNode* c = child(childName))
    {
        c->text = value;
        return;
    }
    XmlNode c;
    c.name = childName;
    c.text = value;
    children.append(c);
}

void XmlNode::removeChild(const QString& childName)
{
    for (int i = children.size() - 1; i >= 0; --i)
    {
        if (children[i].name == childName)
            children.removeAt(i);
    }
}

// ----------------------------------------------------------------------------

QString Gamelist::normalizePath(const QString& path)
{
    QString p = path.trimmed();
    p.replace(QLatin1Char('\\'), QLatin1Char('/'));
    while (p.startsWith(QLatin1String("./")))
        p.remove(0, 2);
    while (p.endsWith(QLatin1Char('/')))
        p.chop(1);
    return p;
}

QString Gamelist::toGamelistPath(const QString& relPath)
{
    return QStringLiteral("./") + relPath;
}

bool Gamelist::parse(const QByteArray& content, Gamelist* out, QString* error)
{
    *out = Gamelist();
    QString text = QString::fromUtf8(content);
    if (text.startsWith(QChar(0xFEFF)))
        text.remove(0, 1);
    // Drop the XML declaration so that the document can be wrapped in a
    // synthetic root (ES-DE writes several root elements).
    static const QRegularExpression decl(QStringLiteral(R"(^\s*<\?xml[^>]*\?>)"));
    text.remove(decl);
    static const QRegularExpression doctype(QStringLiteral(R"(<!DOCTYPE[^>]*>)"));
    text.remove(doctype);

    QXmlStreamReader xml(QStringLiteral("<%1>").arg(kWrapper) + text + QStringLiteral("</%1>").arg(kWrapper));
    // Skip to the wrapper.
    while (!xml.atEnd() && !xml.isStartElement())
        xml.readNext();
    while (!xml.atEnd())
    {
        xml.readNext();
        if (!xml.isStartElement())
            continue;
        XmlNode node = readElement(xml);
        if (node.name == QLatin1String("gameList"))
        {
            for (XmlNode& c : node.children)
            {
                if (c.name != QLatin1String("game") && c.name != QLatin1String("folder"))
                    continue;
                GamelistEntry e;
                e.isFolder = c.name == QLatin1String("folder");
                e.path = normalizePath(c.childText(QStringLiteral("path")));
                e.node = std::move(c);
                if (!e.path.isEmpty())
                    out->m_entries.append(std::move(e));
            }
        }
        else
        {
            out->m_extraRoots.append(std::move(node));
        }
    }
    if (xml.hasError())
    {
        if (error)
            *error = QStringLiteral("XML error at line %1: %2").arg(xml.lineNumber()).arg(xml.errorString());
        out->rebuildIndex();
        return false;
    }
    out->rebuildIndex();
    return true;
}

bool Gamelist::load(const QString& path, Gamelist* out, QString* error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
    {
        if (error)
            *error = f.errorString();
        *out = Gamelist();
        return false;
    }
    return parse(f.readAll(), out, error);
}

QByteArray Gamelist::serialize() const
{
    QString out = QStringLiteral("<?xml version=\"1.0\"?>\n");
    for (const XmlNode& root : m_extraRoots)
        writeElement(out, root, 0);
    out += QLatin1String("<gameList>\n");
    for (const GamelistEntry& e : m_entries)
        writeElement(out, e.node, 1);
    out += QLatin1String("</gameList>\n");
    return out.toUtf8();
}

const GamelistEntry* Gamelist::find(const QString& relPath) const
{
    const auto it = m_index.constFind(relPath);
    return it == m_index.constEnd() ? nullptr : &m_entries[it.value()];
}

void Gamelist::append(const GamelistEntry& entry)
{
    m_index.insert(entry.path, m_entries.size());
    m_entries.append(entry);
}

void Gamelist::rebuildIndex()
{
    m_index.clear();
    for (int i = 0; i < m_entries.size(); ++i)
    {
        if (!m_index.contains(m_entries[i].path))
            m_index.insert(m_entries[i].path, i);
    }
}
