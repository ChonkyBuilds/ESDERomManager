#include "esde/EsdeSystems.hpp"

#include <QFile>
#include <QMutex>
#include <QStringList>
#include <QXmlStreamReader>

namespace
{
struct SystemName
{
    const char* name;
    const char* fullName;
};

// Subset of ES-DE's bundled es_systems.xml.
const SystemName kSystems[] = {
    {"3do", "3DO Interactive Multiplayer"},
    {"adam", "Coleco Adam"},
    {"ags", "Adventure Game Studio"},
    {"amiga", "Commodore Amiga"},
    {"amiga1200", "Commodore Amiga 1200"},
    {"amiga600", "Commodore Amiga 600"},
    {"amigacd32", "Commodore Amiga CD32"},
    {"amstradcpc", "Amstrad CPC"},
    {"android", "Google Android"},
    {"androidapps", "Android Apps"},
    {"androidgames", "Android Games"},
    {"apple2", "Apple II"},
    {"apple2gs", "Apple IIGS"},
    {"arcade", "Arcade"},
    {"arcadia", "Emerson Arcadia 2001"},
    {"archimedes", "Acorn Archimedes"},
    {"arduboy", "Arduboy"},
    {"astrocde", "Bally Astrocade"},
    {"atari2600", "Atari 2600"},
    {"atari5200", "Atari 5200"},
    {"atari7800", "Atari 7800 ProSystem"},
    {"atari800", "Atari 800"},
    {"atarijaguar", "Atari Jaguar"},
    {"atarijaguarcd", "Atari Jaguar CD"},
    {"atarilynx", "Atari Lynx"},
    {"atarist", "Atari ST"},
    {"atarixe", "Atari XE"},
    {"atomiswave", "Sammy Atomiswave"},
    {"bbcmicro", "Acorn BBC Micro"},
    {"c64", "Commodore 64"},
    {"cdimono1", "Philips CD-i"},
    {"cdtv", "Commodore CDTV"},
    {"chailove", "ChaiLove"},
    {"channelf", "Fairchild Channel F"},
    {"coco", "Tandy Color Computer"},
    {"colecovision", "Coleco ColecoVision"},
    {"consolearcade", "Console Arcade Systems"},
    {"cps", "Capcom Play System"},
    {"cps1", "Capcom Play System I"},
    {"cps2", "Capcom Play System II"},
    {"cps3", "Capcom Play System III"},
    {"crvision", "VTech CreatiVision"},
    {"daphne", "Daphne Arcade LaserDisc Emulator"},
    {"desktop", "Desktop Applications"},
    {"doom", "Doom"},
    {"dos", "DOS (PC)"},
    {"dragon32", "Dragon Data Dragon 32"},
    {"dreamcast", "Sega Dreamcast"},
    {"easyrpg", "EasyRPG Game Engine"},
    {"electron", "Acorn Electron"},
    {"emulators", "Emulators"},
    {"famicom", "Nintendo Family Computer"},
    {"fba", "FinalBurn Alpha"},
    {"fbneo", "FinalBurn Neo"},
    {"fds", "Nintendo Famicom Disk System"},
    {"flash", "Adobe Flash"},
    {"fm7", "Fujitsu FM-7"},
    {"fmtowns", "Fujitsu FM Towns"},
    {"fpinball", "Future Pinball"},
    {"gamate", "Bit Corporation Gamate"},
    {"gameandwatch", "Nintendo Game and Watch"},
    {"gamecom", "Tiger Electronics Game.com"},
    {"gamegear", "Sega Game Gear"},
    {"gb", "Nintendo Game Boy"},
    {"gba", "Nintendo Game Boy Advance"},
    {"gbc", "Nintendo Game Boy Color"},
    {"gc", "Nintendo GameCube"},
    {"genesis", "Sega Genesis"},
    {"gmaster", "Hartung Game Master"},
    {"gx4000", "Amstrad GX4000"},
    {"intellivision", "Mattel Electronics Intellivision"},
    {"j2me", "Java 2 Micro Edition (J2ME)"},
    {"kodi", "Kodi Home Theatre Software"},
    {"laserdisc", "LaserDisc Games"},
    {"lcdgames", "LCD Handheld Games"},
    {"lowresnx", "LowRes NX Fantasy Console"},
    {"lutris", "Lutris Open Gaming Platform"},
    {"lutro", "Lutro Game Engine"},
    {"macintosh", "Apple Macintosh"},
    {"mame", "Multiple Arcade Machine Emulator"},
    {"mame-advmame", "AdvanceMAME"},
    {"mastersystem", "Sega Master System"},
    {"megacd", "Sega Mega-CD"},
    {"megacdjp", "Sega Mega-CD (Japan)"},
    {"megadrive", "Sega Mega Drive"},
    {"megadrivejp", "Sega Mega Drive (Japan)"},
    {"megaduck", "Creatronic Mega Duck"},
    {"mess", "Multi Emulator Super System"},
    {"model2", "Sega Model 2"},
    {"model3", "Sega Model 3"},
    {"moto", "Thomson MO/TO Series"},
    {"msx", "MSX"},
    {"msx1", "MSX1"},
    {"msx2", "MSX2"},
    {"msxturbor", "MSX Turbo R"},
    {"mugen", "M.U.G.E.N Game Engine"},
    {"multivision", "Othello Multivision"},
    {"n3ds", "Nintendo 3DS"},
    {"n64", "Nintendo 64"},
    {"n64dd", "Nintendo 64DD"},
    {"naomi", "Sega NAOMI"},
    {"naomi2", "Sega NAOMI 2"},
    {"naomigd", "Sega NAOMI GD-ROM"},
    {"nds", "Nintendo DS"},
    {"neogeo", "SNK Neo Geo"},
    {"neogeocd", "SNK Neo Geo CD"},
    {"neogeocdjp", "SNK Neo Geo CD (Japan)"},
    {"nes", "Nintendo Entertainment System"},
    {"ngage", "Nokia N-Gage"},
    {"ngp", "SNK Neo Geo Pocket"},
    {"ngpc", "SNK Neo Geo Pocket Color"},
    {"odyssey2", "Magnavox Odyssey 2"},
    {"openbor", "OpenBOR Game Engine"},
    {"oric", "Tangerine Computer Systems Oric"},
    {"palm", "Palm OS"},
    {"pc", "IBM PC"},
    {"pc88", "NEC PC-8800 Series"},
    {"pc98", "NEC PC-9800 Series"},
    {"pcarcade", "PC Arcade Systems"},
    {"pcengine", "NEC PC Engine"},
    {"pcenginecd", "NEC PC Engine CD"},
    {"pcfx", "NEC PC-FX"},
    {"pico8", "PICO-8 Fantasy Console"},
    {"plus4", "Commodore Plus/4"},
    {"pokemini", "Nintendo Pokemon Mini"},
    {"ports", "Ports"},
    {"ps2", "Sony PlayStation 2"},
    {"ps3", "Sony PlayStation 3"},
    {"ps4", "Sony PlayStation 4"},
    {"psp", "Sony PlayStation Portable"},
    {"psvita", "Sony PlayStation Vita"},
    {"psx", "Sony PlayStation"},
    {"pv1000", "Casio PV-1000"},
    {"quake", "Quake"},
    {"samcoupe", "MGT SAM Coupe"},
    {"satellaview", "Nintendo Satellaview"},
    {"saturn", "Sega Saturn"},
    {"saturnjp", "Sega Saturn (Japan)"},
    {"scummvm", "ScummVM Game Engine"},
    {"scv", "Epoch Super Cassette Vision"},
    {"sega32x", "Sega Mega Drive 32X"},
    {"sega32xjp", "Sega Super 32X (Japan)"},
    {"sega32xna", "Sega Genesis 32X"},
    {"segacd", "Sega CD"},
    {"sfc", "Nintendo SFC (Super Famicom)"},
    {"sg-1000", "Sega SG-1000"},
    {"sgb", "Nintendo Super Game Boy"},
    {"snes", "Nintendo SNES (Super Nintendo)"},
    {"snesna", "Nintendo SNES (North America)"},
    {"solarus", "Solarus Game Engine"},
    {"spectravideo", "Spectravideo"},
    {"steam", "Valve Steam"},
    {"stv", "Sega Titan Video Game System"},
    {"sufami", "Bandai SuFami Turbo"},
    {"supergrafx", "NEC SuperGrafx"},
    {"supervision", "Watara Supervision"},
    {"supracan", "Funtech Super A'Can"},
    {"switch", "Nintendo Switch"},
    {"symbian", "Symbian"},
    {"tanodragon", "Tano Dragon"},
    {"tg-cd", "NEC TurboGrafx-CD"},
    {"tg16", "NEC TurboGrafx-16"},
    {"ti99", "Texas Instruments TI-99"},
    {"tic80", "TIC-80 Fantasy Computer"},
    {"to8", "Thomson TO8"},
    {"triforce", "Namco-Sega-Nintendo Triforce"},
    {"trs-80", "Tandy TRS-80"},
    {"type-x", "Taito Type X"},
    {"uzebox", "Uzebox Open Source Console"},
    {"vectrex", "GCE Vectrex"},
    {"vic20", "Commodore VIC-20"},
    {"videopac", "Philips Videopac G7000"},
    {"vircon32", "Vircon32 Virtual Console"},
    {"virtualboy", "Nintendo Virtual Boy"},
    {"vpinball", "Visual Pinball"},
    {"vsmile", "VTech V.Smile"},
    {"wasm4", "WASM-4 Fantasy Console"},
    {"wii", "Nintendo Wii"},
    {"wiiu", "Nintendo Wii U"},
    {"windows", "Microsoft Windows"},
    {"windows3x", "Microsoft Windows 3.x"},
    {"windows9x", "Microsoft Windows 9x"},
    {"wonderswan", "Bandai WonderSwan"},
    {"wonderswancolor", "Bandai WonderSwan Color"},
    {"x1", "Sharp X1"},
    {"x68000", "Sharp X68000"},
    {"xbox", "Microsoft Xbox"},
    {"xbox360", "Microsoft Xbox 360"},
    {"zmachine", "Infocom Z-machine"},
    {"zx81", "Sinclair ZX81"},
    {"zxnext", "Sinclair ZX Spectrum Next"},
    {"zxspectrum", "Sinclair ZX Spectrum"},
};

QMutex g_mutex;

QHash<QString, QString>& table()
{
    static QHash<QString, QString> t = [] {
        QHash<QString, QString> h;
        for (const auto& s : kSystems)
            h.insert(QString::fromLatin1(s.name), QString::fromUtf8(s.fullName));
        return h;
    }();
    return t;
}
} // namespace

namespace EsdeSystems
{
QString fullName(const QString& system)
{
    QMutexLocker lock(&g_mutex);
    const auto it = table().constFind(system.toLower());
    return it == table().constEnd() ? system : it.value();
}

void loadOverrides(const QString& esSystemsXmlPath)
{
    QFile f(esSystemsXmlPath);
    if (!f.open(QIODevice::ReadOnly))
        return;
    QXmlStreamReader xml(&f);
    QString name, fullName;
    QString current;
    QMutexLocker lock(&g_mutex);
    while (!xml.atEnd())
    {
        xml.readNext();
        if (xml.isStartElement())
        {
            current = xml.name().toString();
            if (current == QLatin1String("system"))
            {
                name.clear();
                fullName.clear();
            }
            else if (current == QLatin1String("name"))
                name = xml.readElementText().trimmed();
            else if (current == QLatin1String("fullname"))
                fullName = xml.readElementText().trimmed();
        }
        else if (xml.isEndElement() && xml.name() == QLatin1String("system"))
        {
            if (!name.isEmpty() && !fullName.isEmpty())
                table().insert(name.toLower(), fullName);
        }
    }
}

const QStringList& mediaTypes()
{
    static const QStringList types = {
        QStringLiteral("covers"), QStringLiteral("miximages"), QStringLiteral("screenshots"),
        QStringLiteral("titlescreens"), QStringLiteral("marquees"), QStringLiteral("3dboxes"),
        QStringLiteral("backcovers"), QStringLiteral("physicalmedia"), QStringLiteral("fanart"),
        QStringLiteral("custom"), QStringLiteral("manuals"), QStringLiteral("videos"),
    };
    return types;
}

const QStringList& previewMediaTypes()
{
    static const QStringList types = {
        QStringLiteral("covers"), QStringLiteral("miximages"), QStringLiteral("3dboxes"),
        QStringLiteral("screenshots"), QStringLiteral("titlescreens"), QStringLiteral("marquees"),
    };
    return types;
}
} // namespace EsdeSystems
