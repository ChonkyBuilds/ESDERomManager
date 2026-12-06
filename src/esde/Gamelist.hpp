#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QPair>
#include <QString>

// Minimal XML element tree, enough to round-trip ES-DE gamelists.
struct XmlNode
{
    QString name;
    QList<QPair<QString, QString>> attributes;
    QString text;
    QList<XmlNode> children;

    const XmlNode* child(const QString& childName) const;
    XmlNode* child(const QString& childName);
    QString childText(const QString& childName) const;
    void setChildText(const QString& childName, const QString& value);
    void removeChild(const QString& childName);
};

struct GamelistEntry
{
    bool isFolder = false;
    QString path; // normalized: relative to the system folder, no leading "./"
    XmlNode node;

    QString value(const QString& tag) const
    {
        return node.childText(tag);
    }
};

// gamelist.xml: an optional <alternativeEmulator> element followed by
// <gameList> holding <game> and <folder> elements.
class Gamelist
{
public:
    static bool parse(const QByteArray& content, Gamelist* out, QString* error = nullptr);
    static bool load(const QString& path, Gamelist* out, QString* error = nullptr);
    QByteArray serialize() const;

    // "./sub/Game.zip" -> "sub/Game.zip"
    static QString normalizePath(const QString& path);
    static QString toGamelistPath(const QString& relPath);

    const QList<GamelistEntry>& entries() const
    {
        return m_entries;
    }
    QList<GamelistEntry>& entries()
    {
        return m_entries;
    }
    const GamelistEntry* find(const QString& relPath) const;
    void append(const GamelistEntry& entry);
    void rebuildIndex();

    // Root elements other than <gameList> (e.g. <alternativeEmulator>).
    QList<XmlNode>& extraRoots()
    {
        return m_extraRoots;
    }
    const QList<XmlNode>& extraRoots() const
    {
        return m_extraRoots;
    }
    bool isEmpty() const
    {
        return m_entries.isEmpty();
    }

private:
    QList<XmlNode> m_extraRoots;
    QList<GamelistEntry> m_entries;
    QHash<QString, int> m_index;
};
