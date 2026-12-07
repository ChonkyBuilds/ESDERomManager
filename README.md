# ESDE ROM Manager

A desktop app (Windows, Linux, macOS) that keeps the ROMs on an Android emulation handheld in sync with an
[ES-DE](https://es-de.org) library on your computer, over wireless adb.

Tick the games you want on the device, untick the ones you don't, and press **Sync to device**. The app then copies
or deletes the ROMs, their scraped media, the gamelist metadata (including custom names) and your custom collections.

## Features

- **Library view** of the desktop ES-DE collection. It has system and custom-collection filters, search, status
  filters, and a details panel with cover art, metadata and file list.
- **Device state.** Every game shows whether it is on the device, missing files or media, or only on the device.
  Images are matched by name whatever their format: a device `Mario.png` for a desktop `Mario.jpg` shows as a
  different format, and syncing replaces it with the desktop file.
  Games found only on the device can be kept or deleted like any other.
- **Media compare.** Double-click a media file in the details panel to see the desktop and device versions side by
  side, and whether they are identical. Videos and manuals open in your default player or viewer. Device copies are
  fetched into a temporary folder that is removed when the app closes. **Sync using this version** under either side
  replaces the other side's file with it.
- **Only real games are listed.** A file counts as a game only if ES-DE accepts its extension for that system, using
  ES-DE's own lists plus your `custom_systems/es_systems.xml`. Save states and other emulator files next to the ROMs
  (a melonDS `.ml0` in `nds`, say) are left out on the computer and on the device. **Settings › Library** can skip
  more file types.
- **Multi-file games are grouped.**
  - `.m3u`, `.cue`, `.gdi`, `.ccd`, `.mds` and `.toc` files take their discs and tracks with them.
  - Folders named like files (`Game.ps3`, `Game.wiiu`) are treated as one game.
  - Hidden `.discs`-style folders are supported.
- **Metadata sync.**
  - Gamelists are merged so the desktop's names, descriptions and other metadata win.
  - The device's play counts, last-played dates and alternative-emulator choices are preserved.
- **Custom collections** are read from both the computer and the device and merged, so games added to a collection
  on the handheld are kept, and collections that exist only on the device show up too.
  - Select a collection in the sidebar to get an **Include** checkbox column in the game list. Tick or untick games
    to add them to or remove them from that collection. The column is hidden when a system or **All games** is
    selected. You can also right-click games and choose **Add to collection** or **Remove from collection**.
  - A sync saves the merged collections on both sides. The computer's copy lists every game. The device's copy lists
    only the games that are on it, and the collection is enabled in ES-DE's settings there.
- **Sync preview.** Before anything changes, you see what will be copied, updated and deleted, and the free space left.
- **Device manager.** Wireless debugging pairing and connecting, with devices discovered over mDNS. USB devices work too.
  While the app connects to a device and reads its files, a progress window shows what it is doing. Cancel
  disconnects the app from the device.
- **File manager** for the device: browse, upload and download (including drag and drop), new folder, rename, delete.
- **App installer** for `.apk`, `.apks`, `.xapk` and `.apkm`. Splits that don't match the device's ABI are skipped,
  and OBB files are pushed to `Android/obb`. Installed apps can be uninstalled.

The app talks to the adb server directly over its socket protocol (sync service, shell v2, device tracking). The
`adb` binary is used only to start the server and to install apps. If adb isn't found, **Settings › ADB** can download
Google's platform-tools for you.

## Using it

1. **First start:** choose your desktop ROM folder and ES-DE folder (the one holding `gamelists/`, `downloaded_media/`,
   `collections/` and `settings/`). Custom `ROMDirectory` and `MediaDirectory` values in `es_settings.xml` are honoured.
2. **Connect a device:** use **Connect…**.
   - On the device, open **Developer options › Wireless debugging**.
   - Pair it once with **Pair device with pairing code**.
   - Then connect, using the address shown on the Wireless debugging screen. Paired devices on your network appear
     in the list and connect with a double-click.
3. **Device folders:** pick the ES-DE and ROM folders on the device. They are detected automatically when
   `ES-DE/settings/es_settings.xml` exists. The choice is remembered per device, keyed by its serial number, so it
   survives the changing ports of wireless adb.
4. **Tick and sync:** the *Pending* column shows what will happen to each game. **Sync to device** shows a preview, then
   runs the sync. If ES-DE is running on the device, it is restarted afterwards so it loads the new library (this also
   works when ES-DE is your home screen app).
   To sync only part of the library, right-click games and choose **Sync only this game**, or right-click a system
   in the sidebar and choose **Sync this system only**. Right-click a custom collection for **Sync this collection
   only**: it syncs that collection's games with pending changes and saves that one collection file. Everything
   else stays as it is on the device.

Under **Settings › Sync** you choose which media types to copy (videos and manuals are off by default), whether to sync
gamelists and collections, and a few cleanup options.

Command line: `ESDERomManager --device <adb serial>` selects that device as soon as it is online.

## Building

The build needs CMake ≥ 3.21 and a C++20 compiler (MSVC 2022, GCC 11+ or Apple Clang 14+).

```sh
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

If no Qt 6 is found, CMake downloads Qt 6.9.1 into `build/Qt` with [aqt](https://github.com/miurahr/aqtinstall):

- On Windows, the standalone `aqt.exe` is downloaded, so no Python is needed.
- On Linux and macOS, `aqt` must be installed first: `pip install aqtinstall`.

To use an existing Qt instead, pass `-DCMAKE_PREFIX_PATH=/path/to/Qt/6.x/<arch>`.

On Windows the Qt runtime is deployed next to the exe after each build, so `build/Release/ESDERomManager.exe` runs as
is. `cmake --install build --config Release --prefix <dir>` produces a self-contained folder: on Windows that is the
exe with Qt and the MSVC runtime, and on macOS an `.app` bundle. `<dir>` must be an absolute path, because Qt's
deploy step rejects a relative one.

Linux needs the usual Qt build dependencies:
`sudo apt install libgl1-mesa-dev libegl1-mesa-dev libxkbcommon-dev libfontconfig1-dev libfreetype-dev`.

## Continuous integration and releases

- `.github/workflows/ci.yml` builds and tests on Windows, Linux and macOS for every push to `main` and every pull request.
- `.github/workflows/release.yml` runs when a `v*` tag is pushed. It builds and tests on all three platforms, then
  creates a **draft** GitHub release with:
  - `ESDERomManager-<tag>-windows-x64.zip`
  - `ESDERomManager-<tag>-macos-universal.dmg` (Apple Silicon and Intel)
  - `ESDERomManager-<tag>-linux-x86_64.AppImage`
- To test the release build without tagging, open **Actions › Build and Release › Run workflow** and pick a branch.
  It builds the same three packages (named `ESDERomManager-test-<branch>-<commit>-...`) and attaches them to the run
  as artifacts for 14 days, without creating a release.

```sh
git tag v1.0.0
git push origin v1.0.0
```

The app version comes from `git describe`. The macOS build is ad-hoc signed, not notarized. On first launch,
right-click the app and choose **Open**, or run `xattr -cr "/Applications/ESDERomManager.app"`.

## Project layout

```
src/adb/       adb server protocol client (host services, sync, shell v2, device tracking), adb discovery
src/esde/      ES-DE formats: es_settings.xml, gamelist.xml, custom collections, system names
src/library/   desktop library scan and multi-file ROM grouping
src/sync/      device scan, sync planning, metadata merging, background jobs (sync, transfers, APK install)
src/app/       persistent settings
src/ui/        Qt Widgets user interface
tests/         unit tests (Qt Test) for the non-UI code
cmake/         aqt-based Qt download
packaging/     Linux desktop entry
tools/         icon generator (python tools/make_icon.py src/resources/icons) and the ES-DE systems table generator
               (python tools/generate_esde_systems.py)
```

## License

ESDE ROM Manager is free software, licensed under the [GNU General Public License v3.0](LICENSE).
