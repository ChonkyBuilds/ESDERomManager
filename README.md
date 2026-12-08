# ESDE ROM Manager

Pick which games from your computer's [ES-DE](https://es-de.org) library go on your Android emulation handheld, and
keep the handheld in sync, over Wi-Fi or USB.

Your full collection lives on the computer: every ROM, scraped cover, video and game description. The handheld has
less storage, so it only holds a selection. ESDE ROM Manager shows the whole library in one list with a checkbox per
game. Tick the games you want on the handheld, untick the ones you're done with, and press **Sync to device**. The
app then:

- copies the ticked games that aren't on the handheld yet, together with their covers, screenshots, videos and other
  scraped media,
- deletes the unticked games (and their media) from the handheld,
- updates the game names, descriptions and other metadata in ES-DE on the handheld, while keeping your play counts
  and last-played dates,
- keeps your custom collections in step on both sides,
- restarts ES-DE on the handheld, so the new library shows up straight away.

There is no need to re-scrape on the handheld or copy folders by hand.

ESDE ROM Manager runs on Windows, Linux and macOS. It is free software under the GPLv3.

## Features

- **One list for your whole library.** Filter by system or custom collection, search by name, file, developer or
  genre, and show only the games that are on the device, not on it, missing media, or waiting to sync. The details
  panel shows the cover, the description and every file of the game.
- **See what is on the handheld.** Each game shows whether it is on the device, incomplete, missing some media, or
  only on the device (a game you copied there some other way). Device-only games can be kept or deleted like any
  other game.
- **Safe sync.** A preview lists everything that will be copied, updated and deleted, and the free space left
  afterwards, before anything changes.
- **Sync only part of the library.** Right-click a game, a system or a custom collection to sync just that and leave
  everything else on the handheld as it is.
- **Multi-disc and multi-file games are handled.** A `.m3u` playlist or a `.cue` sheet takes its discs and tracks
  with it, and folder games such as `Game.ps3` or `Game.wiiu` are copied as one game.
- **Only real games are listed.** The app uses ES-DE's own list of file types for each system, so save states and
  other emulator files next to your ROMs are never shown as games and never deleted.
- **PC games and Android apps are left alone.** Systems that hold shortcuts to software installed on one machine,
  such as `windows`, `steam` and `epic` on the computer or the Android apps ES-DE imports on the handheld, are skipped
  on both sides. Those shortcuts only work on the machine that made them.
- **Your progress is kept.** Play counts, last-played dates and per-game emulator choices made on the handheld are
  preserved. Everything else (names, descriptions, ratings, ...) comes from the computer.
- **Custom collections.** Collections from the computer and the handheld are merged, so games you added to a
  collection on the handheld are kept. Select a collection to tick games in and out of it right in the list.
- **Media compare.** Double-click a cover or other media file to see the computer and handheld versions side by
  side, and choose which one to keep on both.
- **Device manager.** Pair and connect over wireless debugging, with devices on your network found automatically.
  USB devices work too.
- **Device file manager.** Browse the handheld's storage, upload files and folders (drag and drop or copy and paste
  from your computer), download them, move and copy them on the handheld, and create, rename and delete folders and
  files.
- **App installer.** Install `.apk`, `.apks`, `.xapk` and `.apkm` files on the handheld, including OBB data, and
  uninstall apps.

## What you need

### On the computer

- **Windows 10 (1809) or later, 64-bit**, **macOS 12 or later** (Apple Silicon or Intel), or **a 64-bit Linux**
  with glibc 2.35 or later (Ubuntu 22.04, Debian 12, Fedora 36 and newer).
- **An ES-DE library**: a ROM folder, plus the ES-DE folder with the scraped media and gamelists. The easiest way to
  get it is to install [ES-DE](https://es-de.org) on the computer and scrape your games there. ES-DE itself doesn't
  have to be running. Without gamelists the app still works, but games have no names, descriptions or media beyond
  the ROM files.
  - The ES-DE folder is the one that holds `gamelists`, `downloaded_media`, `collections` and `settings`.
    It is usually `ES-DE` in your home folder (`C:\Users\<you>\ES-DE` on Windows), or the `ES-DE` folder next to
    `ES-DE.exe` for the portable Windows release.
  - Custom ROM and media folders set in ES-DE (`ROMDirectory` and `MediaDirectory`) are picked up automatically.
- **adb** (Android Debug Bridge), from Google's
  [Android SDK Platform-Tools](https://developer.android.com/tools/releases/platform-tools). You don't have to
  install it yourself: if the app can't find adb, click **Get adb...** in the **Connect...** window (or
  **Settings › ADB › Download Android platform-tools from Google**) and it downloads Google's copy for you.
  - The app finds an existing adb on your `PATH`, in `ANDROID_HOME`, in the Android SDK's default folder or in
    `C:\platform-tools`. A different location can be set under **Settings › ADB**.
  - Linux: `sudo apt install adb` (Debian/Ubuntu) or `sudo dnf install android-tools` (Fedora) also works.
  - macOS: `brew install android-platform-tools` also works.
- **Windows only, the Visual C++ runtime** is included in the download, so you don't normally need to install
  anything. If Windows reports that `VCRUNTIME140.dll` or `MSVCP140.dll` is missing, install the
  [Microsoft Visual C++ Redistributable (x64)](https://aka.ms/vs/17/release/vc_redist.x64.exe).

### On the handheld

- **Android 11 or later** for wireless connections. Older Android versions work over a USB cable.
- **ES-DE for Android**, installed and **started at least once**, with its ROM folder chosen during its setup. The
  app finds ES-DE's folders on the device by looking for `ES-DE/settings/es_settings.xml`.
- **Developer options** turned on: open **Settings › About phone** (on some devices **About device** or **System**)
  and tap **Build number** seven times. Then, in **Developer options**, turn on:
  - **Wireless debugging**, to connect over Wi-Fi, or
  - **USB debugging**, to connect with a cable.
- The handheld and the computer on the **same Wi-Fi network**, for wireless connections.
- The handheld **paired with the computer**, once. See
  [Pair the handheld with your computer](#2-pair-the-handheld-with-your-computer-first-time-only).
- **Windows and USB only:** some devices need their maker's USB driver before adb can see them. If the device doesn't
  appear over USB, install the driver from the manufacturer's website (for Google devices, the
  [Google USB Driver](https://developer.android.com/studio/run/win-usb)), or use wireless debugging instead.

## Installing

Download the package for your system from the
[Releases page](https://github.com/ChonkyBuilds/ESDERomManager/releases):

| System | File | How to install |
|---|---|---|
| Windows | `ESDERomManager-<version>-windows-x64.zip` | Unzip anywhere and run `ESDERomManager.exe`. There is no installer. |
| macOS | `ESDERomManager-<version>-macos-universal.dmg` | Open the dmg and drag the app to **Applications**. See the note below. |
| Linux | `ESDERomManager-<version>-linux-x86_64.AppImage` | Make it executable (`chmod +x ESDERomManager-*.AppImage`) and run it. |

- **macOS:** the app isn't notarized by Apple, so the first launch is blocked. Right-click the app and choose
  **Open**, or run `xattr -cr /Applications/ESDERomManager.app` in Terminal.
- **Linux:** AppImages need FUSE 2. If it doesn't start, install it (`sudo apt install libfuse2`, or `libfuse2t64`
  on Ubuntu 24.04), or run it with `--appimage-extract-and-run`.

To build the app yourself, see [BUILDING.md](BUILDING.md).

## Getting started

### 1. Choose your library

On first start, the app asks for:

- **ES-DE folder**: the ES-DE folder on the computer (see [What you need](#on-the-computer)).
- **ROM folder**: the folder with one subfolder per system (`snes`, `psx`, `n64`, ...).
- **Media folder**: leave it empty to use ES-DE's setting or `<ES-DE folder>/downloaded_media`.

You can change these later under **Library › Library folders...**. After a scan the list shows every game.

### 2. Pair the handheld with your computer (first time only)

A handheld has to be paired with a computer once before it can connect. After that, skip to the next step.

**Over Wi-Fi (wireless debugging):**

1. Click **Connect...** in the toolbar.
2. On the handheld, open **Developer options › Wireless debugging** and tap **Pair device with pairing code**. It
   shows an address and a six-digit code.
3. In the app, under **Pair a new device**, enter that address and code and click **Pair**. The handheld also
   appears under **Discovered on the network** while the pairing code is shown, and double-clicking it fills in the
   address.

**Over USB:** plug the handheld in with **USB debugging** turned on. An **Allow USB debugging?** prompt appears on
its screen: tick **Always allow from this computer** and tap **Allow**.

### 3. Connect the handheld

Click **Connect...** in the toolbar.

**Over Wi-Fi:** turn on **Developer options › Wireless debugging** on the handheld. It usually shows up under
**Discovered on the network** after a moment: double-click it to connect. Otherwise, enter the address shown on the
main **Wireless debugging** screen (`192.168.1.20:37000`, say) and click **Connect**. The port changes every time
wireless debugging is turned on, so use the address currently shown.

> **Tip:** to turn wireless debugging on without digging through the settings, open **Developer options › Quick
> settings developer tiles** and turn on **Wireless debugging**. Then add the new tile to the quick settings panel
> (pull down from the top of the screen and tap the pencil icon to edit it). Tap the tile to turn wireless debugging
> on or off, and long-press it to open the **Wireless debugging** screen with the current address.

**Over USB:** plug the handheld in with **USB debugging** turned on. It appears in the device list by itself.

Then choose the device: select it in the list and click **Use this device**, or pick it later from the **Device**
list in the toolbar. The app never picks a device by itself, even when only one is connected.

### 4. Set the device folders

The first time you use a handheld, the **Device folders** window opens. Click **Auto-detect** to find ES-DE's folder
and its ROM folder on the device, or browse to them:

- **ES-DE folder**: usually `/storage/emulated/0/ES-DE`.
- **ROM folder**: the ROM folder you chose in ES-DE's setup, for example `/storage/emulated/0/ROMs` or a folder on
  the SD card.
- **Media folder**: leave it empty to use `<ES-DE folder>/downloaded_media`.

The choice is remembered for each handheld. You can change it under **Device › Device folders...**.

### 5. Tick and sync

The app reads what is on the handheld and ticks every game that is already there.

1. Tick the games you want on the handheld and untick the ones you want removed. The **Pending** column shows what
   will happen to each game: **+ Copy**, **~ Update** or **- Delete**.
2. Click **Sync to device**. The preview lists every change and the free space left afterwards.
3. Click **Start sync**. You can cancel at any time. Work that is finished stays done.

When the sync is done, ES-DE on the handheld restarts and shows the new library.

> **Unticking a game deletes it from the handheld** when you sync, including games that exist only on the handheld.
> The preview always lists these deletions first, so check it before you confirm. Save states, saves and other
> files that aren't games are never deleted.

## Everyday use

### Reading the list

- **Device status** says whether a game is on the device, incomplete (some of its files are missing or have another
  size), on the device but missing media, only on the device, or not on the device.
- **Filters** above the list narrow it down: **On device**, **Not on device**, **Pending changes**, **Ticked**,
  **Media missing on device** and **Only on device**. **Show hidden** includes games marked as hidden in ES-DE.
- **Tick all shown** and **Untick all shown** act on the filtered list, so you can, say, search for a series and tick
  it in one click.
- **Revert** throws away your pending changes and ticks exactly what is on the handheld again.
- A game counts as on the device when every file is there with the same size. Covers and screenshots match by name
  whatever their format: a `Mario.png` on the handheld for a `Mario.jpg` on the computer counts as present, and a
  sync replaces it with the computer's file.

### Syncing part of the library

Right-click to sync only some games. Everything else on the handheld is left exactly as it is.

- On games in the list: **Sync only this game** or **Sync only the N selected games**.
- On a system in the sidebar: **Sync this system only**.
- On a custom collection in the sidebar: **Sync this collection only**. This syncs the collection's games that have
  pending changes and saves that collection file.

### Custom collections

Select a custom collection in the sidebar. An **Include** column appears next to the game names: tick a game to add
it to the collection, untick it to remove it. Right-clicking games also offers **Add to collection** and **Remove
from collection**.

Each collection is a merge of the computer's and the handheld's copies: the list shows every game that is in it on
either side. So a game you add to a collection here, or in ES-DE on the handheld, ends up in that collection on both
sides after the next sync. Removing a game from a collection here removes it on both sides too.

A sync saves the collections on both sides:

- The computer gets the full list, including games that aren't on the handheld and games that were only added on
  the handheld. The collection files in the computer's ES-DE folder are updated, so ES-DE on the computer sees the
  changes as well.
- The handheld gets only the games that are on it after the sync, and the collection is turned on in ES-DE there.

### Comparing media

Double-click a media file (a cover, screenshot, video, manual, ...) in the details panel. The computer and handheld
versions open side by side, with a note saying whether they are identical. **Sync using this version** under either
side copies that file over the other one. Videos and manuals open in your default player or viewer.

### Device files and apps

- The **Device files** tab browses the handheld's storage. **Places** jumps to the internal storage, the SD card,
  or the device's ROM, ES-DE and media folders.
  - **Upload:** drop files or folders from your computer onto it, or copy them in Explorer or Finder and press
    **Ctrl+V** (**Cmd+V** on a Mac). **Upload files...** and **Upload folder...** work too. While you drag, the folder
    the files will go into is highlighted.
  - **Download:** select items and click **Download...**.
  - **Move and copy on the handheld:** drag items onto another folder to move them, or hold **Shift** to copy them.
    **Ctrl+C** and **Ctrl+V** copy as well. Items that already exist in the target folder are skipped, never
    overwritten. Large copies show their progress and can be cancelled; a cancelled copy is removed again.
- The **Apps** tab installs `.apk`, `.apks`, `.xapk` and `.apkm` files (emulators, for example) and uninstalls
  apps. Bundles get only the parts that match the device, and OBB game data goes to `Android/obb`.

## Settings

**Settings** in the toolbar:

- **Sync:**
  - Which media types are copied to the handheld. Videos and manuals are off by default because they take a lot of
    space.
  - Whether gamelists (names, descriptions and so on) and custom collections are written, whether play counts on the
    handheld are kept, and whether copied collections are turned on in ES-DE.
  - Restart ES-DE on the handheld after a sync (on by default and recommended: ES-DE reads its game lists only when
    it starts).
  - Clean-up: remove folders left empty, and delete media on the handheld whose game isn't there.
- **Library:**
  - Extra file types to ignore when scanning.
  - **Excluded systems**: system folders left alone on both sides. Their games aren't listed, copied or deleted,
    and their gamelists and media on the handheld aren't changed. By default these are `ags`, `android`,
    `androidapps`, `androidgames`, `desktop`, `emulators`, `epic`, `kodi`, `lutris`, `pcarcade`, `steam`, `type-x`
    and `windows`, whose entries are shortcuts to installed software: PC games and programs on the computer, and on
    the handheld the apps ES-DE imports and the shortcuts made by Winlator, GameNative or GameHub. Remove a system
    from the list if you do want to sync it.
- **ADB:** the adb program to use, or a download of Google's platform-tools.

The app's own settings are stored in `ESDERomManager.ini`, in `%APPDATA%\ESDERomManager` on Windows and
`~/.config/ESDERomManager` on Linux and macOS.

## Troubleshooting

- **"adb was not found":** click **Get adb...** in the **Connect...** window, or point **Settings › ADB** at your
  `adb`.
- **The device shows as "unauthorized":** look at the handheld's screen and accept the debugging prompt. Tick
  **Always allow from this computer** to skip it next time.
- **Connecting over Wi-Fi fails:** check that both are on the same network and that **Wireless debugging** is still
  on. Use the address and port currently shown on the handheld, because the port changes each time. If the device
  was never paired with this computer, pair it first.
- **"ES-DE was not found" when detecting folders:** start ES-DE on the handheld once and finish its setup, then click
  **Auto-detect** again, or pick the folders by hand.
- **A game is listed as incomplete:** a file is missing on the handheld or has a different size, for example after an
  interrupted copy. Syncing copies the right file again.
- **A file isn't shown as a game:** ES-DE doesn't accept that file type for the system. ES-DE wouldn't list it either.
  If you added the type in ES-DE's `custom_systems/es_systems.xml`, the app uses that too.
- **A whole system is missing, such as `windows` or `steam`:** it is in the excluded systems under
  **Settings › Library**. Remove it from the list to sync it.
- **ES-DE on the handheld still shows the old games:** make sure **Restart ES-DE on the device after syncing** is on
  under **Settings › Sync**, or close and reopen ES-DE yourself.

## Building and contributing

- [BUILDING.md](BUILDING.md): building from source on Windows, Linux and macOS.
- [DEVELOPMENT.md](DEVELOPMENT.md): project layout, tests, continuous integration and releases.

## License

ESDE ROM Manager is free software, licensed under the [GNU General Public License v3.0](LICENSE).

ESDE ROM Manager is not affiliated with the ES-DE project.

## A note on AI

This project was built with extensive help from [Claude Code](https://claude.com/claude-code).