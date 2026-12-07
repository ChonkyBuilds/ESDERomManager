# Development notes

How the source is organised, how it is tested, and how releases are made. To build the app, see
[BUILDING.md](BUILDING.md).

## Project layout

```
src/adb/       adb server protocol client (host services, sync, shell v2, device tracking), finding or
               downloading adb
src/esde/      ES-DE formats: es_settings.xml, gamelist.xml, custom collections, system names and the file
               extensions ES-DE accepts per system
src/library/   desktop library scan and multi-file ROM grouping
src/sync/      device scan, sync planning, metadata merging, background jobs (sync, transfers, APK install)
src/app/       persistent settings
src/util/      size formatting, shell quoting, zip reading
src/ui/        Qt Widgets user interface
tests/         unit tests (Qt Test) for the non-UI code
cmake/         aqt-based Qt download
packaging/     Linux desktop entry
tools/         icon generator and ES-DE systems table generator
```

Everything except `src/ui/` and `src/main.cpp` builds into the static library `erm_core`, which doesn't depend on
Qt Widgets and is unit tested. The app target adds the user interface on top. New non-UI logic belongs in
`erm_core`, with a test.

The app talks to the adb server directly over its socket protocol (sync service, shell v2, device tracking). The
`adb` program is only used to start the server and to install apps.

## Tests

The test suites in `tests/` cover the ES-DE formats, ROM grouping, the adb output parsers and the sync planner:

```sh
ctest --test-dir build -C Release --output-on-failure
```

## Tools

- `python tools/generate_esde_systems.py` regenerates `src/esde/EsdeSystemsData.inc`, the table of systems and the
  file extensions ES-DE accepts for each, from ES-DE's own `es_systems.xml` files. Run it when ES-DE adds systems or
  file types.
- `python tools/make_icon.py src/resources/icons` regenerates the app icon.

## Code style

- `.clang-format` holds the formatting rules (Allman braces, 4 spaces) and `.editorconfig` sets LF line endings.
- The build uses the highest warning level and must stay free of warnings on all three platforms.
- Qt is used with `QT_NO_KEYWORDS`, so write `Q_SIGNALS`, `Q_SLOTS` and `Q_EMIT`.

## Continuous integration

`.github/workflows/ci.yml` builds the app and runs the tests on Windows, Linux (Ubuntu 22.04) and macOS for every
push to `main` and every pull request. The Qt download is cached between runs.

## Releases

`.github/workflows/release.yml` runs when a `v*` tag is pushed:

```sh
git tag v1.0.0
git push origin v1.0.0
```

It builds and tests on all three platforms, then creates a **draft** GitHub release with:

- `ESDERomManager-<tag>-windows-x64.zip`: the exe with Qt and the Visual C++ runtime.
- `ESDERomManager-<tag>-macos-universal.dmg`: a universal (Apple Silicon and Intel) app for macOS 12 and later.
- `ESDERomManager-<tag>-linux-x86_64.AppImage`: built on Ubuntu 22.04 for the widest glibc support.

Review the draft on GitHub and publish it.

The app version comes from `git describe`, so the build needs the tags (`fetch-depth: 0` in the workflows).

The macOS app is signed ad hoc, not notarized. Users have to right-click it and choose **Open** on first launch, or
run `xattr -cr /Applications/ESDERomManager.app`.

### Test builds

To try the release packages without tagging a version, open **Actions › Build and Release › Run workflow** on GitHub
and pick a branch. It builds the same three packages, named `ESDERomManager-test-<branch>-<commit>-...`, and attaches
them to the run as artifacts for 14 days, without creating a release.
