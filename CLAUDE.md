# CLAUDE.md

This file guides Claude sessions on this repository. User documentation is in README.md, build instructions in
BUILDING.md, and the project layout, CI and releases in DEVELOPMENT.md.

## What this is

ESDE ROM Manager is a Qt 6 / C++20 desktop app for Windows, Linux and macOS. It keeps the ROMs on an Android
emulation handheld in sync with an [ES-DE](https://es-de.org) library on the computer, over (wireless) adb.

1. The user ticks games.
2. **Sync to device** shows a preview.
3. The sync then deletes and copies ROMs and media and rewrites the gamelists and custom collections on the device
   (custom collections on the computer too).

Extras:

- A device manager: adb pair and connect, with mDNS discovery.
- A device file manager, shown as a tree.
- An APK, APKS, XAPK and APKM installer.

## Build and test

```sh
cmake -S . -B build                  # downloads Qt 6.9.1 into build/Qt with aqt if no Qt 6 is found
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

How Qt is obtained:

- `cmake/downloadQt.cmake` provides `download_qt`.
- On Windows it fetches the standalone `aqt.exe`, because pip `aqtinstall` can fail on very new Python versions.
- On Linux and macOS, `aqt` comes from `pip install aqtinstall`.
- Don't suggest the Qt online installer or vcpkg.

The dev machine is Windows with MSVC 2022. `build/` is a Visual Studio multi-config build: the exe is
`build/Release/ESDERomManager.exe`, and windeployqt runs after every build so it starts as is. The build uses /W4 and
must stay warning-free.

No GCC or Clang is installed locally, so the Linux and macOS builds are checked only by CI. Keep code portable: no
MSVC-only constructs, explicit standard includes (`<algorithm>`, `<functional>`), no Windows paths in core code.

If linking fails with `LNK1104 cannot open file ...ESDERomManager.exe`, the user has the app open. Do not kill it:
ask them to close it.

## Repository layout

| Path | Contents |
|---|---|
| `src/adb/` | `AdbClient`: adb server protocol over TCP 127.0.0.1:5037 (host services, sync v1/v2, shell v2, `track-devices-l`). `AdbLocator`: finding or downloading platform-tools. `AdbParsers`: pure parsers. |
| `src/esde/` | ES-DE formats: `EsdeSettings` (es_settings.xml), `Gamelist`, `Collections` (`custom-NAME.cfg`), `EsdeSystems` (system names, the file extensions ES-DE accepts per system, media types). |
| `src/library/` | `LibraryScanner` (desktop scan into `Library`) and `RomGrouping` (multi-file games). |
| `src/sync/` | `DeviceScanner`/`DeviceStatus` (DeviceState.*), `SyncPlanner`, `MetadataBuilder`, `DeviceJob` and its subclasses `SyncJob`, `TransferJob` and `ApkInstaller`. |
| `src/app/` | `AppSettings`: typed QSettings, in INI format (`%APPDATA%/ESDERomManager/ESDERomManager.ini` on Windows). |
| `src/util/` | `Format` (sizes, `Format::count` plurals), `ShellQuote` (quoting and batched `rm`), `ZipArchive` (wraps private QZipReader). |
| `src/ui/` | Qt Widgets: `MainWindow`, `DeviceController`, `GameTableModel`, `GameFilterProxy`, `GameDetailsPanel`, `SidebarTree`, `FileManagerWidget`, `AppsWidget`, and dialogs. `AppStyle` (Fusion plus column separator lines in every table and tree). |
| `tests/` | Qt Test suites for the core: `test_esde`, `test_grouping`, `test_adb_parsers` and `test_sync`. |
| `tools/` | `make_icon.py` (app icon) and `generate_esde_systems.py`, which regenerates `src/esde/EsdeSystemsData.inc` from ES-DE's `es_systems.xml` files. |
| `.github/workflows/` | `ci.yml` (build and test on 3 OSes) and `release.yml` (on `v*` tags: zip, universal dmg, AppImage, draft release). |

Everything except `src/ui/` and `main.cpp` builds into the static library `erm_core`, which has no widgets and is unit
tested. The app target adds the UI. Keep new non-UI logic in `erm_core` with a test.

## Core concepts

### Keys and paths

- **Game key:** `system + '/' + relPath`, for example `snes/Zelda.sfc`, `psx/FF7.m3u` or `ps3/Game.ps3` (a folder).
  It is used everywhere: model rows, plans, scopes and collections.
- **`DeviceState`:**
  - `romFiles` is keyed by `system/rel/path`.
  - `mediaFiles` is keyed by `system/type/rel/path`; build it with `DeviceStatus::mediaKey()`.
  - Both map to sizes in bytes.
  - Presence means the same relative path with the same size. There are no checksums and no mtimes.
  - Exception: images match by name across formats (`DeviceStatus::imageVariants`, png/jpg/jpeg/webp/gif/bmp). A
    device `Mario.png` for a desktop `Mario.jpg` is the same cover in a different format, not missing. The planner
    pushes the desktop file and deletes the variant (synced media types only).
- **Media layout:** `<mediaDir>/<system>/<type>/<rom stem>.<ext>`, on both desktop and device.
- **`DeviceProfile`:** keyed by a stable id: `ro.serialno`, then `ro.boot.serialno`, then `android_id`, then the
  serial. This is because wireless serials (`ip:port`) change every session. It holds `romDir`, `esdeDir` and an
  optional `mediaDir` (default `<esdeDir>/downloaded_media`).

### Which files are games

- **ES-DE's rule:** a file counts as a game only if ES-DE accepts its extension for the system.
  `EsdeSystems::extensions()` gives the union over Windows, Linux, macOS and Android, from the generated
  `EsdeSystemsData.inc`. `custom_systems/es_systems.xml` replaces a system's extensions (`loadOverrides`).
- **Unknown systems:** a system folder ES-DE doesn't know accepts every file.
- **Ignore list:** the user's ignored extensions (Settings › Library) apply on top.
- **Both sides:** the rule applies to `LibraryScanner` (through `RomGrouping::group`'s `gameExtensions`) and to
  `DeviceStatus::findDeviceOnly`. So a save state is neither a desktop game nor a device-only item, and a sync never
  deletes it.
- **Not affected:** container members (a `.cue`'s tracks) and the files inside folder games. A container with an
  extension the system doesn't accept claims no members.
- **Folder games:** detection still uses `looksLikeDirectoryGame` and the gamelist, not ES-DE's "folders named with
  a valid extension" rule. ES-DE's `wiiu` list lacks `.wiiu`, so that rule would hide existing `Game.wiiu` folders.
- **Updating the table:** run `python tools/generate_esde_systems.py` to refresh it from ES-DE's repository.
- **Excluded systems** (Settings › Library, `LibraryScanner::defaultExcludedSystems`): systems whose entries launch
  software installed on one machine, such as PC shortcuts (`windows`, `steam`, `epic`, ...) and the `.app` entries
  ES-DE's game importer makes in `androidapps`/`androidgames`. They are stored in `Library::excludedSystems`, so the
  scan, the sync and the device-only search agree:
  - `LibraryScanner` skips their folders, and `findDeviceOnly` skips them on the device.
  - The planner's orphan-media cleanup skips their media, and `SyncJob` doesn't rewrite their gamelists.
  - Their device files stay in `finalRomPaths`, so device collections keep their entries.
  - `MetadataBuilder::desktopCollection` keeps the device's excluded entries out of the desktop collection files.

### Multi-file games (RomGrouping)

- `.m3u`, `.cue`, `.gdi`, `.ccd`, `.mds` and `.toc` files are containers. Their references are resolved
  transitively (m3u → cue → bin), case-insensitively, and the referenced files become members of the container's game.
- Folders named like files (`Game.ps3`, `Game.wiiu`; see `looksLikeDirectoryGame`) are one game.
- Hidden `.discs`-style folders hold members but are never games themselves.

### Sync pipeline

1. **Scan the device.** `DeviceScanner::scan` runs one `find -exec stat` shell per folder, plus `df`, and reads the
   device's `custom-*.cfg` into `DeviceState::collections`. A collection file it can't read fails the scan, because
   writing the merge back without it would drop its device-only entries.
2. **Show status.** `DeviceStatus::compute` gives Present, Partial or Absent, plus the number of missing media.
   `findDeviceOnly` finds items on the device that aren't in the library.
3. **Plan.** `SyncPlanner::plan(...)` is pure and tested. It turns ticks into a `SyncPlan`: pushes, deleteFiles,
   deleteDirs, the final ROM paths and the scoped systems.
   - An optional `scope` (a set of game keys) powers "Sync only this game". Everything outside the scope is left
     exactly as it is on the device, and only the gamelists of `scopedSystems` are rewritten.
   - Orphan-media cleanup is skipped when a scope is given.
4. **Preview.** `SyncPreviewDialog` shows the plan.
5. **Run.** `SyncJob` runs in a worker thread:
   1. Deletions, done first to free space, in batched `rm -rf`. Then empty folders are cleaned up.
   2. Pushes.
   3. Gamelists.
   4. Collections.
   5. Enabling the synced collections in the device's es_settings.xml.
   6. `SyncJob::restartEsde` (Settings › Sync, on by default), also after a cancel, if anything on the device changed.
      If `pidof org.es_de.frontend` finds it running, it is force-stopped and started again: through the HOME intent
      when it is the default launcher, otherwise through its launcher activity.
      - ES-DE reads gamelists only at startup, so a running copy shows the old library.
      - It saves metadata by re-reading `gamelist.xml` and replacing only the games it changed. It writes collections
        and es_settings.xml only when the user edits them. So a running ES-DE doesn't wipe a sync on exit.
      - ES-DE is deliberately **not** stopped before the sync: Android relaunches a force-stopped home app at once,
        mid-sync.
6. **Merge gamelists.** `MetadataBuilder::buildGamelist`:
   - Desired games take the desktop entry.
   - Device-only games keep the device entry.
   - `playcount`, `lastplayed` and `altemulator` always come from the device.
7. **Collections.** `GameTableModel` keeps `Collections::mergeAll(desktop, device)` (desktop order, then the device's
   extra entries) plus the user's edits from the Include column, which survive rescans until synced or reverted.
   `SyncJob` gets the collections to write: all of them (if **Sync custom collections** is on) or only the one from
   "Sync this collection only".
   - On the device, each collection is cut down to the games on it after the sync.
   - On the desktop, the full list is written (`<esdeDir>/collections`, through `QSaveFile`, only if the keys
     changed).
   - Afterwards `MainWindow::reloadDesktopCollections` re-reads the desktop folder and swaps in the library with
     `GameTableModel::replaceLibrary`, which keeps the ticks. A successful sync clears the edits of the collections
     it wrote.
   - Union merge alone can't remove an entry, which is why both sides are written.
8. **After the sync**, the device is rescanned. After a full sync the ticks reset to the device state. After a scoped
   sync, the other games keep their pending ticks (`m_resetSelectionOnNextState`).

### ES-DE format quirks (don't "fix" these)

- **es_settings.xml has no root element.** `EsdeSettings` parses it with a regex, and `setValue` edits one value
  while keeping every other byte. Never round-trip it through an XML writer.
- **gamelist.xml may contain several root elements:** an optional `<alternativeEmulator>`, then `<gameList>`. The
  `Gamelist` parser keeps extra roots, and entries are stored as `XmlNode` trees, so unknown tags round-trip.
- Desktop `ROMDirectory` and `MediaDirectory` settings are honoured, including `~` and `%ESPATH%`.

### adb protocol notes

- **Every `AdbClient` call opens its own connection, and all of them block.** Call them from worker threads
  (QtConcurrent or `DeviceJob`), never from the GUI thread for anything slow. Small exceptions exist, such as
  `ls /storage` in the Places menu.
- **adbd closes a sync session after any FAIL.** `AdbSync` reopens it automatically, so don't add retry loops
  on top.
- **Shell v2 is used when the device supports it**, giving separate stdout and stderr plus the exit code.
  `ShellResult::success()` means the call worked and the exit code was 0.
- **Always quote device paths** with `Shell::quote()`. Use `Shell::batchCommands()` for long path lists, because
  of the command-line length limit.
- **The `adb` binary is used only** to start the server and for `install-multiple`, in `ApkInstaller`.
- **`AdbSync::list` on an unreadable folder** (for example `/data`) returns success with no entries. The UI shows it
  as empty.

### Threading model

- **`DeviceJob`** subclasses are moved to a `QThread` by `TransferProgressDialog::run()`. They report through
  signals, and `cancel()` sets an atomic flag.
- **`DeviceController`**, in the GUI thread, owns the `AdbDeviceTracker` (an asynchronous socket), the current
  serial, profile and `DeviceState`. It uses request counters to drop stale async results. Keep that pattern:
  `m_profileRequest`, and the `m_loadTokens` in `FileManagerWidget`.
- **Busy dialog:** while `DeviceController` resolves a device id or scans, `isBusy()` is true. `MainWindow` then
  shows the modal `BusyDialog` (a painted spinner, the device name and the scanner's current step via
  `QPromise` progress text). It appears at once and stays up at least 500 ms, so quick scans still show.
  `m_connecting` is cleared before `profileNeeded`, so the Device folders dialog never opens underneath it.
- **Cancel** (button, Escape or Alt+F4) calls `DeviceController::cancel()`, which deselects the device. The adb
  calls can't be interrupted, so they finish in the background and their results are dropped by the request
  counter. `setCurrentSerial` resets `m_scanning`, which always belongs to the current request.
- **No auto-selection:** a device is never selected by itself, even when it is the only one. The user picks it in
  the toolbar's device list or with **Use this device** (a device just connected in the Devices dialog is
  highlighted there). Only `--device` selects one without a click.

## UI notes

- **`GameTableModel`** holds one row per desktop game or device-only item, with its check state and its
  `GameDeviceStatus`.
  - `pending(row)` gives what a sync would do.
  - It also exposes `deviceState()` and `mediaTypes()` for the details panel.
- **`GameDetailsPanel`**: the File/Size/Device tree has interactive columns.
  - The columns are auto-fitted until the user resizes one, and "Reset column widths" is in the header menu.
  - The Device column of each file shows ✔, `missing`, `different size` or `not synced` (a media type turned off
    in the Sync settings).
  - Double-clicking a media file emits `compareMediaRequested`; `MainWindow::compareMedia` opens a
    `MediaCompareDialog`. Device copies are pulled (`DeviceStatus::deviceMediaKey` also matches another extension)
    into `MediaPreviewCache`, a `QTemporaryDir` with its own thread pool that `MainWindow` owns, so it goes on close.
    There is no Qt Multimedia: videos open in the system player.
  - "Sync using this version" pushes the desktop file to `targetRemotePath` (the desktop file's media key), or copies
    the pulled device file over the desktop one. Either way a copy with another extension on the replaced side is
    deleted. No rescan follows: `DeviceController::setMediaFile` patches the `DeviceState`, and
    `LibraryScanner::replaceMedia` patches a copy of the `Library`, keeping the ticks.
- **`MainWindow::showTableMenu`** offers "Sync only this game / the N selected games", plus "Add to / Remove from
  collection" for the current collection. **`MainWindow::showSidebarMenu`** offers "Sync this system only" on a
  system (all its games with pending changes, hidden ones included), and `showCollectionMenu` offers "Sync this
  collection only" on a collection (its games with pending changes, plus that collection file even with no game
  changes).
- **Include column** (`GameTableModel::ColCollection`): it is the last logical column, so saved header states still
  fit, and it is moved next to the name when it sits at the end.
  - It edits the model's `currentCollection()`, which is the collection selected in the sidebar, or none.
  - It is shown only while a collection is selected and a device is scanned (`MainWindow::updateCollectionColumn`).
  - It is left out of the header menu.
- **`FileManagerWidget`** is a lazy tree on a `QStandardItemModel` and a `QSortFilterProxyModel`.
  - Folder items carry `PathRole` (the full path) and `StateRole` (NotLoaded, Loading or Loaded), plus a
    "Loading..." placeholder child (with an empty `PathRole`) so the expand arrow shows.
  - `reloadDir(path)` re-lists one folder and re-expands its open subfolders through `m_pendingExpand`.
  - Uploads, new folders and pastes go to `targetDir()`: the selected folder, the selected file's folder, or the top
    folder. Drops go to `dropTargetDir()`, the same rule for the row under the cursor, and that folder's row is
    tinted while dragging (`setDropHighlight`; nothing for the top folder).
  - Dragging and Ctrl+C carry device paths as `application/x-esderommanager-device-paths` (the serial, then one path
    per line). `DeviceTreeView::startDrag` builds that data itself, because the base class would remove the rows
    after a move. Dropping them moves (Shift copies), and Ctrl+V copies. Local files on the clipboard are uploaded.
  - Copies and moves on the device are `TransferJob::CopyOnDevice`/`MoveOnDevice`: one `cp -R` or `mv` running in
    the background on the device, with its pid in `/data/local/tmp` for Cancel. Progress comes from polling `du` on
    the targets, which also keeps the call alive (cp prints nothing). `TransferJob::checkOnDevice` refuses `/proc`,
    `/sys`, `/dev`, the root folder and a folder into itself. Dragging to Explorer or Finder isn't supported: they
    need the files to exist on the computer before the drop.
- **Command line:** `--device <serial>` selects that device once it is online. It is also handy for testing.

## Conventions

- **Formatting:** `.clang-format` (Microsoft base, Allman braces, 4 spaces, `ColumnLimit: 0`, so existing line
  breaks are kept; lines run to roughly 140 columns). `.editorconfig` sets LF line endings.
- **Qt:** `QT_NO_KEYWORDS` is on, so write `Q_SIGNALS`, `Q_SLOTS` and `Q_EMIT`.
  - Use `QStringLiteral` and `QLatin1String`/`QLatin1Char` for literals.
  - Use `Format::count(n, "game")` for plurals, never `"%1 game(s)"`.
- **Comments** explain *why*, or a non-obvious format detail. Keep them short.
- **User-facing text** is plain and sentence-case ("Sync to device", "Device folders"). Settings paths are written
  `Settings › Sync`.
- **Feature work:** update README.md when a user-visible feature changes, and BUILDING.md or DEVELOPMENT.md for
  build, layout, CI or release changes. Add or extend tests for planner, parser or format changes.

## Testing against a device

- **Emulator:**
  - The Android SDK is at `%LOCALAPPDATA%/Android/Sdk`, and the AVD is `Pixel_9`.
  - Start it headless: `emulator -avd Pixel_9 -no-window -no-audio -no-boot-anim -no-snapshot -read-only -port 5580`.
  - The serial is `emulator-5580`.
  - Wait for `sys.boot_completed`, then for `/storage/emulated/0` to be mounted.
  - Kill it afterwards with `adb -s emulator-5580 emu kill`.
- **Git Bash:** `export MSYS_NO_PATHCONV=1` before `adb push/shell` with device paths, otherwise MSYS rewrites
  `/sdcard/...`.
- **Driving the UI:** sending mouse input to the window is unreliable. Use a small Qt harness instead: a separate
  CMake project in the scratchpad that compiles the needed `src/ui/*.cpp` files and links `build/Release/erm_core.lib`.
  It drives widgets through `findChild`, actions and models, and saves `QWidget::grab()` screenshots.
  - Run it with `PATH` and `QT_PLUGIN_PATH` pointing at `build/Release`. Otherwise Qt shows a blocking "no platform
    plugin" message box and the harness hangs.
  - Close the modal dialogs it opens (for example "Device folders" for an unconfigured device) with a timer on
    `QApplication::activeModalWidget()`.
- **Real device:** if a physical device is connected, ask before using it, and never write to it without asking.
- **Clean up afterwards:** remove test INI changes in `%APPDATA%/ESDERomManager` and test files pushed to devices.

## CI and release

- **CI** (`ci.yml`) runs on windows-latest, ubuntu-22.04 and macos-latest: configure, build, then ctest. Qt is
  cached in `build/Qt`.
- **Release** (`release.yml`) runs on a `v*` tag.
  - Windows: `cmake --install` produces a flat zip with the MSVC runtime, via `InstallRequiredSystemLibraries`.
  - macOS: a universal arm64;x86_64 build with a 12.0 deployment target, macdeployqt, an ad-hoc signature and a dmg.
  - Linux: linuxdeploy with the Qt plugin builds an AppImage (`APPIMAGE_EXTRACT_AND_RUN=1`).
  - The result is a draft GitHub release created with softprops/action-gh-release.
  - `workflow_dispatch` (the **Run workflow** button) builds the same packages as run artifacts, named
    `test-<branch>-<sha7>` through `PKG_VERSION`. The `release` job runs only for a pushed `v*` tag.
- **Quote `-D` arguments that contain dots** in workflow `run:` lines (`"-DERM_QT_VERSION=..."`). Windows steps run
  in PowerShell, which splits an unquoted `-DX=6.9.1` into `-DX=6` and `.9.1`.
- **macOS AGL workaround:** `CMakeLists.txt` drops `AGL` from `WrapOpenGL::WrapOpenGL`. Qt 6.9.1 always links that
  framework, but newer Xcode SDKs don't ship it. It can go once Qt is upgraded to a version that checks for it.
- **Clang warnings MSVC doesn't give:** for example `-Woverloaded-virtual`. Don't name a method like a virtual of the
  Qt base class with other parameter types (that is why it's `SidebarTree::setGameModel`).
- **CMake details that matter:**
  - `CMAKE_INSTALL_BINDIR "."` on Windows must be set before the first `find_package(Qt6)`.
  - The version comes from `git describe`, and `APP_VERSION_NUMERIC` is used for the macOS bundle.
  - The deploy script passes `--no-opengl-sw --no-system-d3d-compiler --no-system-dxc-compiler --no-compiler-runtime`.
- The workflows are modelled on the user's MultiMonitorTools repository.

## Status

- The project is licensed under GPLv3 (`LICENSE`).
- Git: the default branch is `main`. Commit or push only when asked. Never commit `build/`, local settings or
  anything with personal data (names, emails, local paths, device serials or IPs). Use example addresses such as
  `192.168.1.20` in tests and placeholders.
- The Linux and macOS builds have not been run yet; the first CI run will check them.
