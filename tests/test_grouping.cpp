#include "library/RomGrouping.hpp"

#include <QtTest>

using RomGrouping::File;
using RomGrouping::Group;

namespace
{
const Group* findGroup(const QVector<Group>& groups, const QString& relPath)
{
    for (const Group& g : groups)
    {
        if (g.relPath == relPath)
            return &g;
    }
    return nullptr;
}
} // namespace

class TestGrouping : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void extensionAndStem()
    {
        QCOMPARE(RomGrouping::extension(QStringLiteral("a/Game (Disc 1).CUE")), QStringLiteral("cue"));
        QCOMPARE(RomGrouping::extension(QStringLiteral(".hidden")), QString());
        QCOMPARE(RomGrouping::extension(QStringLiteral("dir.x/noext")), QString());
        QCOMPARE(RomGrouping::stem(QStringLiteral("sub/Game.p8.png")), QStringLiteral("sub/Game.p8"));
        QCOMPARE(RomGrouping::stem(QStringLiteral("Game.ps3")), QStringLiteral("Game"));
        QCOMPARE(RomGrouping::stem(QStringLiteral("dir.x/noext")), QStringLiteral("dir.x/noext"));
    }

    void cueReferences()
    {
        const QByteArray cue = "FILE \"Game (Track 1).bin\" BINARY\r\n  TRACK 01 MODE2/2352\r\nFILE Track2.bin BINARY\n";
        QCOMPARE(RomGrouping::parseReferences(QStringLiteral("sub/Game.cue"), cue),
                 (QStringList{QStringLiteral("sub/Game (Track 1).bin"), QStringLiteral("sub/Track2.bin")}));
    }

    void m3uReferences()
    {
        const QByteArray m3u = "#EXTM3U\n.discs/Game (Disc 1).chd\n.discs/Game (Disc 2).chd\n\n../../escape.chd\n";
        QCOMPARE(RomGrouping::parseReferences(QStringLiteral("Game.m3u"), m3u),
                 (QStringList{QStringLiteral(".discs/Game (Disc 1).chd"), QStringLiteral(".discs/Game (Disc 2).chd")}));
    }

    void gdiReferences()
    {
        const QByteArray gdi = "3\n1 0 4 2352 track01.bin 0\n2 756 0 2352 \"track 02.raw\" 0\n3 45000 4 2352 track03.bin 0\n";
        QCOMPARE(RomGrouping::parseReferences(QStringLiteral("Game.gdi"), gdi),
                 (QStringList{QStringLiteral("track01.bin"), QStringLiteral("track 02.raw"), QStringLiteral("track03.bin")}));
    }

    void directoryGames()
    {
        QVERIFY(RomGrouping::looksLikeDirectoryGame(QStringLiteral("Demon's Souls.ps3")));
        QVERIFY(RomGrouping::looksLikeDirectoryGame(QStringLiteral("Zelda.wiiu")));
        QVERIFY(!RomGrouping::looksLikeDirectoryGame(QStringLiteral("Mr. Do")));
        QVERIFY(!RomGrouping::looksLikeDirectoryGame(QStringLiteral("Vol. 2")));
        QVERIFY(!RomGrouping::looksLikeDirectoryGame(QStringLiteral("Hacks")));
        QVERIFY(!RomGrouping::looksLikeDirectoryGame(QStringLiteral(".hidden")));
    }

    void groupsMultiDisc()
    {
        const QVector<File> files = {
            {QStringLiteral("FF7.m3u"), 100, false},
            {QStringLiteral("FF7 (Disc 1).cue"), 100, false},
            {QStringLiteral("FF7 (Disc 1).bin"), 1000, false},
            {QStringLiteral("FF7 (Disc 2).cue"), 100, false},
            {QStringLiteral("FF7 (Disc 2).BIN"), 1000, false},
            {QStringLiteral("Crash.chd"), 500, false},
            {QStringLiteral("readme.txt"), 5, false},
            {QStringLiteral(".hidden/stray.chd"), 5, true},
            {QStringLiteral("Sonic.bin"), 512, false},
        };
        const QHash<QString, QByteArray> contents = {
            {QStringLiteral("FF7.m3u"), "FF7 (Disc 1).cue\nFF7 (Disc 2).cue\n"},
            {QStringLiteral("FF7 (Disc 1).cue"), "FILE \"FF7 (Disc 1).bin\" BINARY\n"},
            {QStringLiteral("FF7 (Disc 2).cue"), "FILE \"FF7 (Disc 2).bin\" BINARY\n"}, // case differs from disk
        };
        const QVector<Group> groups = RomGrouping::group(files, {QStringLiteral("txt")},
                                                         [&](const QString& rel) { return contents.value(rel); });
        QCOMPARE(groups.size(), 3);
        const Group* ff7 = findGroup(groups, QStringLiteral("FF7.m3u"));
        QVERIFY(ff7);
        QCOMPARE(ff7->members.size(), 5);
        QVERIFY(ff7->members.contains(QStringLiteral("FF7 (Disc 2).BIN")));
        QVERIFY(findGroup(groups, QStringLiteral("Crash.chd")));
        QVERIFY(findGroup(groups, QStringLiteral("Sonic.bin")));
        QVERIFY(!findGroup(groups, QStringLiteral("readme.txt")));
    }

    void systemExtensions()
    {
        const QVector<File> files = {
            {QStringLiteral("Mario Kart.nds"), 100, false},
            {QStringLiteral("Mario Kart.ml0"), 10, false}, // melonDS save state
            {QStringLiteral("Mario Kart.ml1"), 10, false},
            {QStringLiteral("Zelda.zip"), 50, false},
            {QStringLiteral("Disc.cue"), 1, false},
            {QStringLiteral("Disc.bin"), 9, false},
        };
        auto read = [](const QString& rel) {
            return rel == QLatin1String("Disc.cue") ? QByteArray("FILE \"Disc.bin\" BINARY\n") : QByteArray();
        };
        // .cue is not valid here: it is no game and claims no tracks, so Disc.bin stands alone, as in ES-DE.
        const QVector<Group> groups = RomGrouping::group(files, {}, read, {QStringLiteral("nds"), QStringLiteral("zip"), QStringLiteral("bin")});
        QStringList names;
        for (const Group& g : groups)
            names << g.relPath;
        names.sort();
        QCOMPARE(names, (QStringList{QStringLiteral("Disc.bin"), QStringLiteral("Mario Kart.nds"), QStringLiteral("Zelda.zip")}));
        // Without extensions (an unknown system) every file counts.
        QCOMPARE(RomGrouping::group(files, {}, read).size(), 5);
    }
};

QTEST_GUILESS_MAIN(TestGrouping)
#include "test_grouping.moc"
