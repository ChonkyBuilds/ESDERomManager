#include "esde/Collections.hpp"
#include "esde/EsdeSettings.hpp"
#include "esde/Gamelist.hpp"

#include <QtTest>

class TestEsde : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void gamelistParsesMultipleRoots()
    {
        const QByteArray xml = R"(<?xml version="1.0"?>
<alternativeEmulator>
	<label>Snes9x - Current</label>
</alternativeEmulator>
<gameList>
	<game>
		<path>./Super Mario World (USA).zip</path>
		<name>Super Mario World</name>
		<desc>Mario &amp; Luigi</desc>
		<playcount>3</playcount>
	</game>
	<folder>
		<path>./Hacks</path>
		<name>Hacks</name>
	</folder>
	<game>
		<path>./Hacks/SMW Kaizo.sfc</path>
		<name>Kaizo Mario</name>
	</game>
</gameList>
)";
        Gamelist g;
        QString error;
        QVERIFY2(Gamelist::parse(xml, &g, &error), qPrintable(error));
        QCOMPARE(g.extraRoots().size(), 1);
        QCOMPARE(g.extraRoots().first().name, QStringLiteral("alternativeEmulator"));
        QCOMPARE(g.entries().size(), 3);
        const GamelistEntry* e = g.find(QStringLiteral("Super Mario World (USA).zip"));
        QVERIFY(e);
        QCOMPARE(e->value(QStringLiteral("desc")), QStringLiteral("Mario & Luigi"));
        QVERIFY(g.find(QStringLiteral("Hacks"))->isFolder);
        QCOMPARE(g.find(QStringLiteral("Hacks/SMW Kaizo.sfc"))->value(QStringLiteral("name")), QStringLiteral("Kaizo Mario"));
    }

    void gamelistRoundTrip()
    {
        const QByteArray xml = "<?xml version=\"1.0\"?>\n<gameList>\n\t<game>\n\t\t<path>./a &amp; b.zip</path>\n\t\t<name>A &lt;B&gt;</name>\n\t</game>\n</gameList>\n";
        Gamelist g;
        QVERIFY(Gamelist::parse(xml, &g));
        QCOMPARE(g.serialize(), xml);
        Gamelist again;
        QVERIFY(Gamelist::parse(g.serialize(), &again));
        QCOMPARE(again.entries().first().path, QStringLiteral("a & b.zip"));
    }

    void normalizePath()
    {
        QCOMPARE(Gamelist::normalizePath(QStringLiteral("./sub/Game.zip")), QStringLiteral("sub/Game.zip"));
        QCOMPARE(Gamelist::normalizePath(QStringLiteral(".\\Game.zip")), QStringLiteral("Game.zip"));
        QCOMPARE(Gamelist::normalizePath(QStringLiteral("./Game.ps3/")), QStringLiteral("Game.ps3"));
    }

    void settingsParseAndSet()
    {
        const QByteArray content = R"(<?xml version="1.0"?>
<bool name="ShowHiddenFiles" value="true" />
<string name="ROMDirectory" value="/storage/1234-ABCD/ROMs" />
<string name="MediaDirectory" value="" />
<string name="CollectionSystemsCustom" value="RPGs" />
)";
        const auto values = EsdeSettings::parse(content);
        QCOMPARE(values.value(QStringLiteral("ROMDirectory")), QStringLiteral("/storage/1234-ABCD/ROMs"));
        QCOMPARE(values.value(QStringLiteral("ShowHiddenFiles")), QStringLiteral("true"));

        const QByteArray updated = EsdeSettings::setValue(content, QStringLiteral("string"), QStringLiteral("CollectionSystemsCustom"), QStringLiteral("RPGs,Hacks & Mods"));
        const auto v2 = EsdeSettings::parse(updated);
        QCOMPARE(v2.value(QStringLiteral("CollectionSystemsCustom")), QStringLiteral("RPGs,Hacks & Mods"));
        QCOMPARE(v2.value(QStringLiteral("ROMDirectory")), QStringLiteral("/storage/1234-ABCD/ROMs"));
        QVERIFY(updated.contains("&amp;"));

        const QByteArray appended = EsdeSettings::setValue(content, QStringLiteral("string"), QStringLiteral("NewKey"), QStringLiteral("x"));
        QCOMPARE(EsdeSettings::parse(appended).value(QStringLiteral("NewKey")), QStringLiteral("x"));
    }

    void collections()
    {
        const QByteArray cfg = "%ROMPATH%/snes/Super Mario World.zip\n%ROMPATH%/psx/Game/Game.m3u\r\nC:/Games/ROMs/gba/Hack.gba\n/other/place/x.zip\n\n";
        const QStringList keys = Collections::parse(cfg, QStringLiteral("C:/Games/ROMs"));
        QCOMPARE(keys, (QStringList{QStringLiteral("snes/Super Mario World.zip"), QStringLiteral("psx/Game/Game.m3u"), QStringLiteral("gba/Hack.gba")}));
        QCOMPARE(Collections::serialize({QStringLiteral("snes/a.zip")}), QByteArray("%ROMPATH%/snes/a.zip\n"));
        QCOMPARE(Collections::nameFromFileName(QStringLiteral("custom-My Hacks.cfg")), QStringLiteral("My Hacks"));
        QCOMPARE(Collections::nameFromFileName(QStringLiteral("favorites.cfg")), QString());
    }
};

QTEST_GUILESS_MAIN(TestEsde)
#include "test_esde.moc"
