# Building ESDE ROM Manager

Ready-made packages are on the [Releases page](https://github.com/ChonkyBuilds/ESDERomManager/releases). This page
is for building the app from source.

## Requirements

- **CMake 3.21** or later.
- **A C++20 compiler:**
  - Windows: Visual Studio 2022 (MSVC) with the **Desktop development with C++** workload.
  - Linux: GCC 11 or later.
  - macOS: Apple Clang 14 or later (Xcode 14 or the Command Line Tools).
- **Qt 6.5** or later (Widgets, Network, Concurrent and the private Core headers). If CMake doesn't find one, it
  downloads Qt 6.9.1 for you (see below).
- **Git**, so the version number can be read from the tags.
- **Linux only**, the usual Qt build dependencies. On Debian or Ubuntu:

  ```sh
  sudo apt install libgl1-mesa-dev libegl1-mesa-dev libxkbcommon-dev libfontconfig1-dev libfreetype-dev
  ```

## Build and test

```sh
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

On Windows the Qt runtime is copied next to the exe after each build, so `build/Release/ESDERomManager.exe` runs as
is. On Linux and macOS the app is `build/ESDERomManager` (`build/ESDERomManager.app` on macOS).

## Getting Qt

If no Qt 6 is found, the configure step downloads Qt 6.9.1 into `build/Qt` with
[aqt](https://github.com/miurahr/aqtinstall). It is downloaded once and reused.

- **Windows:** the standalone `aqt.exe` is downloaded, so no Python is needed.
- **Linux and macOS:** install `aqt` first with `pip install aqtinstall`.

Another Qt version can be requested with `"-DERM_QT_VERSION=6.x.y"`. Keep the quotes in PowerShell, which otherwise
splits the argument at the first dot.

To use a Qt that is already installed, point CMake at it. It must include the private headers, which the official
Qt packages and aqt always do. With a Linux distribution's Qt, install them too (`qt6-base-private-dev` on Debian
and Ubuntu).

```sh
cmake -S . -B build -DCMAKE_PREFIX_PATH=/path/to/Qt/6.x.y/<arch>
```

## Making a self-contained package

```sh
cmake --install build --config Release --prefix <absolute path>
```

- **Windows:** a folder with the exe, the Qt libraries and plugins, and the Visual C++ runtime, so it runs on PCs
  without the Visual C++ Redistributable.
- **macOS:** an `.app` bundle with Qt inside.
- **Linux:** the binary, a desktop entry and the icon, in the usual `bin` and `share` layout. The release AppImage is
  made from this with [linuxdeploy](https://github.com/linuxdeploy/linuxdeploy); see `.github/workflows/release.yml`.

The prefix must be an absolute path, because Qt's deploy step rejects a relative one.

The packages published on GitHub are built by the release workflow, described in [DEVELOPMENT.md](DEVELOPMENT.md).
