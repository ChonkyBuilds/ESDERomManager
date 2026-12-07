#include "library/LibraryScanner.hpp"
#include "sync/MetadataBuilder.hpp"
#include "sync/SyncPlanner.hpp"

#include <QtTest>

namespace
{
Game makeGame(const QString& system, const QString& rel, QVector<GameFile> files, QVector<MediaFile> media = {})
{
    Game g;
    g.system = system;
    g.relPath = rel;
    g.key = system + QLatin1Char('/') + rel;
    g.name = rel;
    g.files = std::move(files);
    for (const GameFile& f : g.files)
        g.totalSize += f.size;
    g.media = std::move(media);
    return g;
}

Library makeLibrary()
{
    Library lib;
    lib.romDir = QStringLiteral("C:/ROMs");
    lib.esdeDir = QStringLiteral("C:/ES-DE");
    lib.mediaDir = QStringLiteral("C:/ES-DE/downloaded_media");
    lib.games << makeGame(QStringLiteral("snes"), QStringLiteral("Mario.zip"), {{QStringLiteral("Mario.zip"), 100}},
                          {{QStringLiteral("covers"), QStringLiteral("Mario.png"), 10}, {QStringLiteral("videos"), QStringLiteral("Mario.mp4"), 999}});
    lib.games << makeGame(QStringLiteral("snes"), QStringLiteral("Zelda.zip"), {{QStringLiteral("Zelda.zip"), 200}},
                          {{QStringLiteral("covers"), QStringLiteral("Zelda.png"), 20}});
    lib.games << makeGame(QStringLiteral("psx"), QStringLiteral("FF7.m3u"),
                          {{QStringLiteral("FF7.m3u"), 1}, {QStringLiteral("FF7 (Disc 1).chd"), 1000}, {QStringLiteral("FF7 (Disc 2).chd"), 1000}});
    Game ps3 = makeGame(QStringLiteral("ps3"), QStringLiteral("Demon.ps3"), {{QStringLiteral("Demon.ps3/PS3_GAME/EBOOT.BIN"), 50}});
    ps3.isDirectory = true;
    lib.games << ps3;
    for (int i = 0; i < lib.games.size(); ++i)
        lib.gameIndex.insert(lib.games[i].key, i);
    return lib;
}

DeviceProfile profile()
{
    DeviceProfile p;
    p.id = QStringLiteral("dev");
    p.romDir = QStringLiteral("/sd/ROMs");
    p.esdeDir = QStringLiteral("/sd/ES-DE");
    return p;
}
} // namespace

class TestSync : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void statusAndPlan()
    {
        const Library lib = makeLibrary();
        DeviceState state;
        state.valid = true;
        state.romFiles.insert(QStringLiteral("snes/Zelda.zip"), 200);
        state.romFiles.insert(QStringLiteral("psx/FF7.m3u"), 1);
        state.romFiles.insert(QStringLiteral("psx/FF7 (Disc 1).chd"), 1000);
        state.romFiles.insert(QStringLiteral("ps3/Demon.ps3/PS3_GAME/EBOOT.BIN"), 50);
        state.romFiles.insert(QStringLiteral("ps3/Demon.ps3/PS3_GAME/USRDIR/extra.dat"), 70);
        state.romFiles.insert(QStringLiteral("gba/Orphan.gba"), 300);
        state.romFiles.insert(QStringLiteral("snes/systeminfo.txt"), 1);
        state.mediaFiles.insert(QStringLiteral("snes/covers/Zelda.png"), 20);
        state.mediaFiles.insert(QStringLiteral("gba/covers/Orphan.png"), 5);

        const QSet<QString> types = {QStringLiteral("covers")};
        QCOMPARE(DeviceStatus::compute(lib.games[0], state, types).presence, Presence::Absent);
        QCOMPARE(DeviceStatus::compute(lib.games[1], state, types).presence, Presence::Present);
        QCOMPARE(DeviceStatus::compute(lib.games[1], state, types).mediaMissing, 0);
        QCOMPARE(DeviceStatus::compute(lib.games[2], state, types).presence, Presence::Partial);

        const QVector<DeviceOnlyItem> orphans = DeviceStatus::findDeviceOnly(lib, state, {QStringLiteral("txt")});
        QCOMPARE(orphans.size(), 1);
        QCOMPARE(orphans.first().key, QStringLiteral("gba/Orphan.gba"));

        // Want: Mario (new), Zelda (keep), FF7 (complete); drop Demon.ps3 and the orphan.
        SyncOptions opts;
        opts.mediaTypes = types;
        const QSet<QString> checked = {QStringLiteral("snes/Mario.zip"), QStringLiteral("snes/Zelda.zip"), QStringLiteral("psx/FF7.m3u")};
        const SyncPlan plan = SyncPlanner::plan(lib, state, profile(), checked, orphans, {}, opts);

        QCOMPARE(plan.copyGames, QStringList{QStringLiteral("snes/Mario.zip")});
        QCOMPARE(plan.updateGames, QStringList{QStringLiteral("psx/FF7.m3u")});
        QCOMPARE(plan.deleteGames.size(), 2);
        QCOMPARE(plan.romBytes, qint64(100 + 1000));
        QCOMPARE(plan.mediaFiles, 1); // Mario cover only, videos not selected
        QCOMPARE(plan.mediaBytes, qint64(10));
        QVERIFY(plan.deleteDirs.contains(QStringLiteral("/sd/ROMs/ps3/Demon.ps3")));
        QVERIFY(plan.deleteFiles.contains(QStringLiteral("/sd/ROMs/gba/Orphan.gba")));
        QVERIFY(plan.deleteFiles.contains(QStringLiteral("/sd/ES-DE/downloaded_media/gba/covers/Orphan.png")));
        QVERIFY(!plan.deleteFiles.contains(QStringLiteral("/sd/ROMs/snes/systeminfo.txt")));

        bool pushesMarioCover = false;
        for (const PushOp& op : plan.pushes)
            pushesMarioCover |= op.remotePath == QStringLiteral("/sd/ES-DE/downloaded_media/snes/covers/Mario.png") &&
                                op.localPath == QStringLiteral("C:/ES-DE/downloaded_media/snes/covers/Mario.png");
        QVERIFY(pushesMarioCover);

        QVERIFY(plan.finalRomPaths.contains(QStringLiteral("snes/Mario.zip")));
        QVERIFY(plan.finalRomPaths.contains(QStringLiteral("snes")));
        QVERIFY(plan.finalRomPaths.contains(QStringLiteral("psx/FF7 (Disc 2).chd")));
        QVERIFY(!plan.finalRomPaths.contains(QStringLiteral("ps3/Demon.ps3")));
        QVERIFY(!plan.finalRomPaths.contains(QStringLiteral("ps3/Demon.ps3/PS3_GAME/USRDIR/extra.dat")));
        QVERIFY(!plan.finalRomPaths.contains(QStringLiteral("gba/Orphan.gba")));
        QVERIFY(plan.systemsWithDeletions.contains(QStringLiteral("ps3")));
    }

    void deviceMediaKey()
    {
        const Library lib = makeLibrary();
        const Game& mario = lib.games[0];
        const MediaFile& cover = mario.media[0]; // covers/Mario.png
        DeviceState state;
        state.valid = true;
        QVERIFY(DeviceStatus::deviceMediaKey(mario, cover, state).isEmpty());

        // Same stem in another type or system does not count.
        state.mediaFiles.insert(QStringLiteral("snes/screenshots/Mario.png"), 10);
        state.mediaFiles.insert(QStringLiteral("nes/covers/Mario.png"), 10);
        state.mediaFiles.insert(QStringLiteral("snes/covers/Mario Kart.png"), 10);
        QVERIFY(DeviceStatus::deviceMediaKey(mario, cover, state).isEmpty());

        state.mediaFiles.insert(QStringLiteral("snes/covers/Mario.jpg"), 12);
        QCOMPARE(DeviceStatus::deviceMediaKey(mario, cover, state), QStringLiteral("snes/covers/Mario.jpg"));
        QCOMPARE(DeviceStatus::imageVariants(mario, cover, state), QStringList{QStringLiteral("snes/covers/Mario.jpg")});
        state.mediaFiles.insert(QStringLiteral("snes/covers/Mario.png"), 11);
        QCOMPARE(DeviceStatus::deviceMediaKey(mario, cover, state), QStringLiteral("snes/covers/Mario.png"));
        QCOMPARE(DeviceStatus::imageVariants(mario, cover, state), QStringList{QStringLiteral("snes/covers/Mario.jpg")});

        // Only images match across formats: a video needs the same extension.
        const MediaFile& video = mario.media[1]; // videos/Mario.mp4
        state.mediaFiles.insert(QStringLiteral("snes/videos/Mario.mkv"), 999);
        QVERIFY(DeviceStatus::deviceMediaKey(mario, video, state).isEmpty());
        QVERIFY(DeviceStatus::imageVariants(mario, video, state).isEmpty());
        QVERIFY(DeviceStatus::isImageFile(QStringLiteral("a/b.JPEG")));
        QVERIFY(!DeviceStatus::isImageFile(QStringLiteral("a.png/b")));
    }

    void imageFormatChange()
    {
        // Desktop has Mario.png; the device has the cover as Mario.jpg. Syncing replaces it: push the png, delete the jpg.
        const Library lib = makeLibrary();
        DeviceState state;
        state.valid = true;
        state.romFiles.insert(QStringLiteral("snes/Mario.zip"), 100);
        state.mediaFiles.insert(QStringLiteral("snes/covers/Mario.jpg"), 7);
        const QSet<QString> types = {QStringLiteral("covers")};
        QCOMPARE(DeviceStatus::compute(lib.games[0], state, types).mediaMissing, 1);

        SyncOptions opts;
        opts.mediaTypes = types;
        const SyncPlan plan = SyncPlanner::plan(lib, state, profile(), {QStringLiteral("snes/Mario.zip")}, {}, {}, opts);
        QCOMPARE(plan.pushes.size(), 1);
        QCOMPARE(plan.pushes.first().remotePath, QStringLiteral("/sd/ES-DE/downloaded_media/snes/covers/Mario.png"));
        QCOMPARE(plan.deleteFiles, QStringList{QStringLiteral("/sd/ES-DE/downloaded_media/snes/covers/Mario.jpg")});
        QCOMPARE(plan.updateGames, QStringList{QStringLiteral("snes/Mario.zip")});

        // A turned-off media type is left alone.
        opts.mediaTypes = {QStringLiteral("screenshots")};
        const SyncPlan untouched = SyncPlanner::plan(lib, state, profile(), {QStringLiteral("snes/Mario.zip")}, {}, {}, opts);
        QVERIFY(untouched.deleteFiles.isEmpty());
        QVERIFY(untouched.pushes.isEmpty());
    }

    void replaceMedia()
    {
        Library lib = makeLibrary();
        lib.games[0].mediaSize = 10 + 999; // makeGame leaves the total to the scanner
        QVERIFY(LibraryScanner::replaceMedia(&lib, QStringLiteral("snes/Mario.zip"), 0, QStringLiteral("Mario.jpg"), 25));
        QCOMPARE(lib.games[0].media[0].relPath, QStringLiteral("Mario.jpg"));
        QCOMPARE(lib.games[0].media[0].size, qint64(25));
        QCOMPARE(lib.games[0].mediaSize, qint64(25 + 999));
        QCOMPARE(lib.localMediaPath(lib.games[0], lib.games[0].media[0]), QStringLiteral("C:/ES-DE/downloaded_media/snes/covers/Mario.jpg"));
        QVERIFY(!LibraryScanner::replaceMedia(&lib, QStringLiteral("snes/Nope.zip"), 0, QStringLiteral("x.png"), 1));
        QVERIFY(!LibraryScanner::replaceMedia(&lib, QStringLiteral("snes/Mario.zip"), 2, QStringLiteral("x.png"), 1));
    }

    void setCollections()
    {
        Library lib = makeLibrary();
        lib.games[1].collections << QStringLiteral("Old");
        LibraryScanner::setCollections(&lib, {{QStringLiteral("RPGs"), {QStringLiteral("snes/Zelda.zip"), QStringLiteral("gba/dev.gba")}},
                                              {QStringLiteral("Mario"), {QStringLiteral("snes/Mario.zip"), QStringLiteral("snes/Zelda.zip")}}});
        QCOMPARE(lib.collections.size(), 2);
        QCOMPARE(lib.games[0].collections, QStringList{QStringLiteral("Mario")});
        QCOMPARE(lib.games[1].collections, (QStringList{QStringLiteral("Mario"), QStringLiteral("RPGs")}));
        QVERIFY(lib.games[2].collections.isEmpty());
    }

    void deviceOnlySkipsNonGames()
    {
        const Library lib = makeLibrary();
        DeviceState state;
        state.valid = true;
        state.romFiles.insert(QStringLiteral("nds/Mario Kart.nds"), 100);
        state.romFiles.insert(QStringLiteral("nds/Mario Kart.ml0"), 10); // save state next to the ROM
        state.romFiles.insert(QStringLiteral("nds/saves/Mario Kart.dsv"), 10);
        state.romFiles.insert(QStringLiteral("snes/Mario.srm"), 10);      // save of a desktop game
        state.romFiles.insert(QStringLiteral("mysystem/Game.whatever"), 5); // unknown system: everything counts
        state.romFiles.insert(QStringLiteral("ps3/Other.ps3/PS3_GAME/EBOOT.BIN"), 5); // folder game: all its files
        const QVector<DeviceOnlyItem> orphans = DeviceStatus::findDeviceOnly(lib, state, {});
        QStringList keys;
        for (const DeviceOnlyItem& item : orphans)
            keys << item.key;
        QCOMPARE(keys, (QStringList{QStringLiteral("mysystem/Game.whatever"), QStringLiteral("nds/Mario Kart.nds"),
                                    QStringLiteral("ps3/Other.ps3")}));
    }

    void excludedSystems()
    {
        // The desktop scan skips excluded system folders, whatever their case.
        QTemporaryDir root;
        const QString roms = root.filePath(QStringLiteral("ROMs"));
        for (const QString& rel : {QStringLiteral("snes/Mario.sfc"), QStringLiteral("steam/Hades.steam"), QStringLiteral("Windows/Doom.bat")})
        {
            QVERIFY(QDir().mkpath(QFileInfo(roms + QLatin1Char('/') + rel).absolutePath()));
            QFile f(roms + QLatin1Char('/') + rel);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("x");
        }
        LibraryScanOptions options;
        options.romDir = roms;
        options.esdeDir = root.filePath(QStringLiteral("ES-DE"));
        options.excludedSystems = {QStringLiteral("steam"), QStringLiteral(" windows ")};
        const std::shared_ptr<Library> scanned = LibraryScanner::scan(options);
        QVERIFY(scanned);
        QCOMPARE(scanned->games.size(), 1);
        QCOMPARE(scanned->games.first().key, QStringLiteral("snes/Mario.sfc"));
        QVERIFY(scanned->isExcluded(QStringLiteral("Windows")));
        QVERIFY(LibraryScanner::defaultExcludedSystems().contains(QStringLiteral("androidapps")));

        // On the device they are neither device-only items nor orphaned media, and they stay in the final paths.
        Library lib = makeLibrary();
        lib.excludedSystems = {QStringLiteral("androidapps")};
        DeviceState state;
        state.valid = true;
        state.romFiles.insert(QStringLiteral("androidapps/Chrome.app"), 1);
        state.romFiles.insert(QStringLiteral("gba/Orphan.gba"), 300);
        state.mediaFiles.insert(QStringLiteral("androidapps/covers/Chrome.png"), 5);
        state.mediaFiles.insert(QStringLiteral("gba/covers/Orphan.png"), 5);
        state.mediaFiles.insert(QStringLiteral("gba/covers/Gone.png"), 5);
        const QVector<DeviceOnlyItem> orphans = DeviceStatus::findDeviceOnly(lib, state, {});
        QCOMPARE(orphans.size(), 1);
        QCOMPARE(orphans.first().key, QStringLiteral("gba/Orphan.gba"));

        SyncOptions opts;
        opts.deleteOrphanMedia = true;
        const SyncPlan plan = SyncPlanner::plan(lib, state, profile(), {}, orphans, {QStringLiteral("gba/Orphan.gba")}, opts);
        QCOMPARE(plan.deleteFiles, QStringList{QStringLiteral("/sd/ES-DE/downloaded_media/gba/covers/Gone.png")});
        QVERIFY(plan.finalRomPaths.contains(QStringLiteral("androidapps/Chrome.app")));

        // The computer's collection keeps its own excluded entries but doesn't take the device's.
        const QString snes = QStringLiteral("snes/a.zip"), pc = QStringLiteral("steam/Hades.steam"), app = QStringLiteral("androidapps/Chrome.app");
        const auto excluded = [](const QString& key) { return key.startsWith(QLatin1String("steam/")) || key.startsWith(QLatin1String("androidapps/")); };
        QCOMPARE(MetadataBuilder::desktopCollection({snes, pc, app}, {pc, snes}, excluded), (QStringList{snes, pc}));
    }

    void keepCheckedOrphan()
    {
        const Library lib = makeLibrary();
        DeviceState state;
        state.valid = true;
        state.romFiles.insert(QStringLiteral("gba/Orphan.gba"), 300);
        const QVector<DeviceOnlyItem> orphans = DeviceStatus::findDeviceOnly(lib, state, {});
        const SyncPlan plan = SyncPlanner::plan(lib, state, profile(), {}, orphans, {QStringLiteral("gba/Orphan.gba")}, SyncOptions());
        QVERIFY(plan.deleteFiles.isEmpty());
        QVERIFY(plan.finalRomPaths.contains(QStringLiteral("gba/Orphan.gba")));
    }

    void scopedPlan()
    {
        const Library lib = makeLibrary();
        DeviceState state;
        state.valid = true;
        state.romFiles.insert(QStringLiteral("snes/Zelda.zip"), 200);
        state.romFiles.insert(QStringLiteral("psx/FF7.m3u"), 1);
        state.romFiles.insert(QStringLiteral("psx/FF7 (Disc 1).chd"), 1000);
        state.romFiles.insert(QStringLiteral("gba/Orphan.gba"), 300);
        state.mediaFiles.insert(QStringLiteral("snes/covers/Zelda.png"), 20);
        state.mediaFiles.insert(QStringLiteral("gba/covers/Unrelated.png"), 5);
        const QVector<DeviceOnlyItem> orphans = DeviceStatus::findDeviceOnly(lib, state, {});
        SyncOptions opts;
        opts.mediaTypes = {QStringLiteral("covers")};
        opts.deleteOrphanMedia = true;
        // Ticks: Mario wanted, Zelda unticked, FF7 wanted (incomplete), orphan unticked.
        const QSet<QString> checked = {QStringLiteral("snes/Mario.zip"), QStringLiteral("psx/FF7.m3u")};

        // Only Zelda: it is deleted; Mario is not copied, FF7 not completed, the orphan kept.
        const QSet<QString> scope = {QStringLiteral("snes/Zelda.zip")};
        const SyncPlan plan = SyncPlanner::plan(lib, state, profile(), checked, orphans, {}, opts, &scope);
        QVERIFY(plan.scoped);
        QCOMPARE(plan.deleteGames, QStringList{QStringLiteral("snes/Zelda.zip")});
        QVERIFY(plan.copyGames.isEmpty() && plan.updateGames.isEmpty() && plan.pushes.isEmpty());
        QCOMPARE(plan.deleteFiles.size(), 2); // Zelda.zip + its cover, no orphan media cleanup
        QCOMPARE(plan.scopedSystems, QSet<QString>{QStringLiteral("snes")});
        QVERIFY(plan.desiredDesktopKeys.contains(QStringLiteral("psx/FF7.m3u"))); // untouched but on the device
        QVERIFY(!plan.desiredDesktopKeys.contains(QStringLiteral("snes/Mario.zip")));
        QVERIFY(plan.finalRomPaths.contains(QStringLiteral("gba/Orphan.gba")));
        QVERIFY(!plan.finalRomPaths.contains(QStringLiteral("psx/FF7 (Disc 2).chd")));

        // Only Mario: copied, nothing deleted.
        const QSet<QString> scope2 = {QStringLiteral("snes/Mario.zip")};
        const SyncPlan plan2 = SyncPlanner::plan(lib, state, profile(), checked, orphans, {}, opts, &scope2);
        QCOMPARE(plan2.copyGames, QStringList{QStringLiteral("snes/Mario.zip")});
        QVERIFY(plan2.deleteGames.isEmpty() && plan2.deleteFiles.isEmpty());
        QVERIFY(plan2.desiredDesktopKeys.contains(QStringLiteral("snes/Zelda.zip")));
    }

    void gamelistMerge()
    {
        Gamelist desktop;
        QVERIFY(Gamelist::parse(R"(<gameList>
<game><path>./Mario.zip</path><name>Super Mario (Custom)</name><playcount>9</playcount><altemulator>Mesen</altemulator></game>
<game><path>./Zelda.zip</path><name>Zelda</name></game>
<folder><path>./Hacks</path><name>My Hacks</name></folder>
<game><path>./Hacks/Kaizo.sfc</path><name>Kaizo</name></game>
<folder><path>./Empty</path><name>Unused</name></folder>
</gameList>)", &desktop));
        Gamelist device;
        QVERIFY(Gamelist::parse(R"(<alternativeEmulator><label>Snes9x</label></alternativeEmulator>
<gameList>
<game><path>./Mario.zip</path><name>Old name</name><playcount>2</playcount><lastplayed>20240101T000000</lastplayed><altemulator>Snes9x</altemulator></game>
<game><path>./Zelda.zip</path><name>Zelda</name></game>
<game><path>./DeviceOnly.zip</path><name>Device game</name></game>
<game><path>./Gone.zip</path><name>Deleted earlier</name></game>
</gameList>)", &device));

        const QSet<QString> desired = {QStringLiteral("Mario.zip"), QStringLiteral("Hacks/Kaizo.sfc")};
        const QSet<QString> all = {QStringLiteral("Mario.zip"), QStringLiteral("Zelda.zip"), QStringLiteral("Hacks/Kaizo.sfc")};
        const QSet<QString> onDevice = {QStringLiteral("Mario.zip"), QStringLiteral("Hacks"), QStringLiteral("Hacks/Kaizo.sfc"), QStringLiteral("DeviceOnly.zip")};
        const Gamelist out = MetadataBuilder::buildGamelist(&desktop, &device, desired, all,
                                                            [&](const QString& p) { return onDevice.contains(p); }, true);

        QCOMPARE(out.extraRoots().size(), 1); // device's alternativeEmulator kept
        const GamelistEntry* mario = out.find(QStringLiteral("Mario.zip"));
        QVERIFY(mario);
        QCOMPARE(mario->value(QStringLiteral("name")), QStringLiteral("Super Mario (Custom)")); // desktop metadata
        QCOMPARE(mario->value(QStringLiteral("playcount")), QStringLiteral("2"));             // device stats
        QCOMPARE(mario->value(QStringLiteral("lastplayed")), QStringLiteral("20240101T000000"));
        QCOMPARE(mario->value(QStringLiteral("altemulator")), QStringLiteral("Snes9x"));      // device emulator
        QVERIFY(!out.find(QStringLiteral("Zelda.zip")));                                      // being deleted
        QVERIFY(out.find(QStringLiteral("DeviceOnly.zip")));                                  // device-only game kept
        QVERIFY(!out.find(QStringLiteral("Gone.zip")));                                       // file no longer there
        QVERIFY(out.find(QStringLiteral("Hacks")));                                           // folder in use
        QVERIFY(!out.find(QStringLiteral("Empty")));                                          // unused folder dropped
    }

    void collectionAndSettings()
    {
        const QSet<QString> onDevice = {QStringLiteral("snes/a.zip"), QStringLiteral("gba/dev.gba")};
        const QSet<QString> desktopGames = {QStringLiteral("snes/a.zip"), QStringLiteral("snes/b.zip")};
        const QStringList keys = MetadataBuilder::buildCollection(
            {QStringLiteral("snes/a.zip"), QStringLiteral("snes/b.zip")}, {QStringLiteral("gba/dev.gba"), QStringLiteral("snes/b.zip")},
            [&](const QString& k) { return onDevice.contains(k); }, [&](const QString& k) { return desktopGames.contains(k); });
        QCOMPARE(keys, (QStringList{QStringLiteral("snes/a.zip"), QStringLiteral("gba/dev.gba")}));

        bool changed = false;
        const QByteArray s = MetadataBuilder::enableCustomCollections("<string name=\"CollectionSystemsCustom\" value=\"A\" />\n",
                                                                      {QStringLiteral("A"), QStringLiteral("B")}, &changed);
        QVERIFY(changed);
        QVERIFY(s.contains("value=\"A,B\""));
        MetadataBuilder::enableCustomCollections(s, {QStringLiteral("B")}, &changed);
        QVERIFY(!changed);
    }
};

QTEST_GUILESS_MAIN(TestSync)
#include "test_sync.moc"
