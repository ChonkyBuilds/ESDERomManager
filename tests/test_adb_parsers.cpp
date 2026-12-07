#include "adb/AdbParsers.hpp"
#include "sync/ApkInstaller.hpp"
#include "sync/TransferJob.hpp"
#include "util/ShellQuote.hpp"

#include <QtTest>

class TestAdbParsers : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void devicesLong()
    {
        const QString text = QStringLiteral(
            "192.168.1.20:41235     device product:odin2 model:AYN_Odin2 device:odin2 transport_id:3\n"
            "R58M123456             unauthorized usb:1-1 transport_id:4\n"
            "adb-XYZ._adb-tls-connect._tcp device product:rp4 model:Retroid_Pocket_4_Pro device:rp4 transport_id:5\n");
        const QVector<AdbDevice> devs = AdbParsers::parseDevicesLong(text);
        QCOMPARE(devs.size(), 3);
        QCOMPARE(devs[0].serial, QStringLiteral("192.168.1.20:41235"));
        QCOMPARE(devs[0].model, QStringLiteral("AYN_Odin2"));
        QVERIFY(devs[0].isOnline());
        QVERIFY(devs[0].isNetwork());
        QCOMPARE(devs[1].state, QStringLiteral("unauthorized"));
        QVERIFY(!devs[1].isNetwork());
        QVERIFY(devs[2].isNetwork());
        QCOMPARE(devs[2].transportId, QStringLiteral("5"));
    }

    void mdns()
    {
        const QString text = QStringLiteral(
            "List of discovered mdns services\n"
            "adb-R58M123-AbCdEf\t_adb-tls-connect._tcp.\t192.168.1.20:41235\n"
            "adb-R58M123-AbCdEf\t_adb-tls-pairing._tcp.\t192.168.1.20:37011\n");
        const QVector<MdnsService> s = AdbParsers::parseMdnsServices(text);
        QCOMPARE(s.size(), 2);
        QVERIFY(s[0].isConnect());
        QVERIFY(s[1].isPairing());
        QCOMPARE(s[1].address, QStringLiteral("192.168.1.20:37011"));
    }

    void sizeListing()
    {
        const QByteArray text = "1048576 ./snes/Super Mario World.zip\n12 ./psx/Game Dir/Track 1.bin\r\ngarbage\n0 ./empty.txt\n";
        const auto m = AdbParsers::parseSizeListing(text);
        QCOMPARE(m.size(), 3);
        QCOMPARE(m.value(QStringLiteral("snes/Super Mario World.zip")), qint64(1048576));
        QCOMPARE(m.value(QStringLiteral("psx/Game Dir/Track 1.bin")), qint64(12));
    }

    void du()
    {
        QCOMPARE(AdbParsers::parseDuTotal(QStringLiteral("12\t/sdcard/ROMs/snes\n3\t/sdcard/ROMs/My Game.zip\n")), qint64(15) * 1024);
        QCOMPARE(AdbParsers::parseDuTotal(QStringLiteral("du: /sdcard/x: No such file or directory\n")), qint64(0));
        QCOMPARE(AdbParsers::parseDuTotal(QString()), qint64(0));
    }

    void checkOnDevice()
    {
        const QString roms = QStringLiteral("/sdcard/ROMs");
        QVERIFY(TransferJob::checkOnDevice({roms + QStringLiteral("/snes")}, QStringLiteral("/sdcard/Backup")).isEmpty());
        QVERIFY(TransferJob::checkOnDevice({roms + QStringLiteral("/snes")}, QStringLiteral("/sdcard/ROMs/snes2")).isEmpty());
        // Into itself, or into one of its own folders.
        QVERIFY(!TransferJob::checkOnDevice({roms}, roms).isEmpty());
        QVERIFY(!TransferJob::checkOnDevice({roms}, roms + QStringLiteral("/snes")).isEmpty());
        // System folders whose files can block when read, and the root.
        QVERIFY(!TransferJob::checkOnDevice({QStringLiteral("/proc/self")}, QStringLiteral("/sdcard")).isEmpty());
        QVERIFY(!TransferJob::checkOnDevice({QStringLiteral("/sys")}, QStringLiteral("/sdcard")).isEmpty());
        QVERIFY(!TransferJob::checkOnDevice({QStringLiteral("/")}, QStringLiteral("/sdcard")).isEmpty());
        QVERIFY(TransferJob::checkOnDevice({QStringLiteral("/devices")}, QStringLiteral("/sdcard")).isEmpty()); // not /dev
    }

    void df()
    {
        qint64 avail = 0, total = 0;
        QVERIFY(AdbParsers::parseDf(QStringLiteral("Filesystem     1K-blocks     Used Available Use% Mounted on\n"
                                                   "/dev/fuse      238000000 100000000 138000000  43% /storage/emulated\n"),
                                    &avail, &total));
        QCOMPARE(avail, qint64(138000000) * 1024);
        QCOMPARE(total, qint64(238000000) * 1024);
        // Wrapped filesystem name
        QVERIFY(AdbParsers::parseDf(QStringLiteral("Filesystem 1K-blocks Used Available Use% Mounted on\n"
                                                   "/dev/block/vold/public:179,1\n"
                                                   "  500000 1000 499000 1% /mnt/media_rw/1234-ABCD\n"),
                                    &avail, &total));
        QCOMPARE(avail, qint64(499000) * 1024);
    }

    void resolvedActivity()
    {
        QCOMPARE(AdbParsers::parseResolvedActivity(QStringLiteral("priority=0 preferredOrder=0 match=0x108000 specificIndex=-1 isDefault=true\n"
                                                                  "org.es_de.frontend/.MainActivity\n")),
                 QStringLiteral("org.es_de.frontend/.MainActivity"));
        QCOMPARE(AdbParsers::parseResolvedActivity(QStringLiteral("com.example.launcher/com.example.launcher.Home\r\n")),
                 QStringLiteral("com.example.launcher/com.example.launcher.Home"));
        QVERIFY(AdbParsers::parseResolvedActivity(QStringLiteral("No activity found\n")).isEmpty());
        QVERIFY(AdbParsers::parseResolvedActivity(QString()).isEmpty());
    }

    void shellQuote()
    {
        QCOMPARE(Shell::quote(QStringLiteral("Mario's Game (USA).zip")), QStringLiteral("'Mario'\\''s Game (USA).zip'"));
        const QStringList many(500, QStringLiteral("/storage/emulated/0/ROMs/snes/A very long file name for batching.zip"));
        const QStringList cmds = Shell::batchCommands(QStringLiteral("rm -f --"), many, 4000);
        QVERIFY(cmds.size() > 1);
        int count = 0;
        for (const QString& c : cmds)
        {
            QVERIFY(c.toUtf8().size() <= 4000 + 200);
            QVERIFY(c.startsWith(QStringLiteral("rm -f --")));
            count += c.count(QStringLiteral("'/storage"));
        }
        QCOMPARE(count, 500);
    }

    void apkSplitSelection()
    {
        const QStringList entries = {QStringLiteral("base.apk"), QStringLiteral("split_config.arm64_v8a.apk"),
                                     QStringLiteral("split_config.armeabi_v7a.apk"), QStringLiteral("split_config.x86_64.apk"),
                                     QStringLiteral("split_config.xxhdpi.apk"), QStringLiteral("split_config.en.apk")};
        const QStringList sel = ApkInstallJob::selectSplits(entries, {QStringLiteral("arm64-v8a"), QStringLiteral("armeabi-v7a")});
        QCOMPARE(sel.first(), QStringLiteral("base.apk"));
        QVERIFY(sel.contains(QStringLiteral("split_config.arm64_v8a.apk")));
        QVERIFY(!sel.contains(QStringLiteral("split_config.armeabi_v7a.apk")));
        QVERIFY(!sel.contains(QStringLiteral("split_config.x86_64.apk")));
        QVERIFY(sel.contains(QStringLiteral("split_config.xxhdpi.apk")));
        QVERIFY(sel.contains(QStringLiteral("split_config.en.apk")));

        const QStringList bundletool = {QStringLiteral("splits/base-master.apk"), QStringLiteral("splits/base-arm64_v8a.apk"),
                                        QStringLiteral("splits/base-x86.apk"), QStringLiteral("standalones/standalone-arm64_v8a.apk")};
        const QStringList sel2 = ApkInstallJob::selectSplits(bundletool, {QStringLiteral("arm64-v8a")});
        QCOMPARE(sel2.size(), 2);
        QVERIFY(sel2.contains(QStringLiteral("splits/base-master.apk")));
        QVERIFY(sel2.contains(QStringLiteral("splits/base-arm64_v8a.apk")));
    }
};

QTEST_GUILESS_MAIN(TestAdbParsers)
#include "test_adb_parsers.moc"
