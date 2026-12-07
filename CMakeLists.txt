cmake_minimum_required(VERSION 3.21)
project(ESDERomManager LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(WIN32)
    # Flat layout on Windows: the exe sits at the root of the release zip.
    # Must precede the first find_package(Qt6), which records the install folders.
    set(CMAKE_INSTALL_BINDIR ".")
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")

option(ERM_BUILD_TESTS "Build unit tests" ON)
set(ERM_QT_VERSION "6.9.1" CACHE STRING "Qt version downloaded with aqt when no Qt 6 is found")
# A bare "6" would make aqt pick the newest Qt, which its mirrors may not have yet. PowerShell turns an unquoted
# -DERM_QT_VERSION=6.9.1 into "6" by splitting the argument at the dot.
if(NOT ERM_QT_VERSION MATCHES "^6\\.[0-9]+\\.[0-9]+$")
    message(FATAL_ERROR "ERM_QT_VERSION must be a full Qt 6 version such as 6.9.1, not '${ERM_QT_VERSION}'. "
                        "In PowerShell, quote the argument: \"-DERM_QT_VERSION=6.9.1\".")
endif()

# --- Qt ---------------------------------------------------------------------
# Use an existing Qt 6 (Qt6_DIR / CMAKE_PREFIX_PATH, e.g. set by CI), otherwise
# download one with aqt into the build folder.
find_package(Qt6 6.5 QUIET COMPONENTS Core)
if(NOT Qt6_FOUND)
    include(downloadQt)
    if(WIN32)
        if(MSVC)
            set(_qt_arch "win64_msvc2022_64")
        else()
            set(_qt_arch "win64_mingw")
        endif()
        set(_qt_host "windows")
    elseif(APPLE)
        set(_qt_arch "clang_64")
        set(_qt_host "mac")
    else()
        set(_qt_arch "linux_gcc_64")
        set(_qt_host "linux")
    endif()
    message(STATUS "Qt 6 not found -> downloading ${ERM_QT_VERSION} with aqt...")
    download_qt(${ERM_QT_VERSION} "" ${_qt_host} ${_qt_arch} "${CMAKE_BINARY_DIR}/Qt" _qt_prefix)
    list(APPEND CMAKE_PREFIX_PATH "${_qt_prefix}")
    set(CMAKE_PREFIX_PATH "${CMAKE_PREFIX_PATH}" CACHE PATH "Prefix path for CMake packages" FORCE)
    unset(Qt6_DIR CACHE)
endif()

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets Network Concurrent)
# Qt 6.9.1 links the long-deprecated AGL framework on macOS even when the SDK doesn't have it, and newer Xcode SDKs
# no longer ship it ("ld: framework 'AGL' not found"). Nothing uses AGL, so drop it from Qt's OpenGL link list.
if(APPLE AND TARGET WrapOpenGL::WrapOpenGL)
    get_target_property(_erm_gl_libs WrapOpenGL::WrapOpenGL INTERFACE_LINK_LIBRARIES)
    if(_erm_gl_libs)
        list(FILTER _erm_gl_libs EXCLUDE REGEX "AGL")
        set_property(TARGET WrapOpenGL::WrapOpenGL PROPERTY INTERFACE_LINK_LIBRARIES "${_erm_gl_libs}")
    endif()
endif()
# QZipReader (private Qt API) is used to unpack APK bundles and platform-tools.
find_package(Qt6 REQUIRED COMPONENTS CorePrivate)
qt_standard_project_setup()

set(CMAKE_AUTOGEN_BUILD_DIR "${CMAKE_BINARY_DIR}/_autogen")
set_property(GLOBAL PROPERTY AUTOGEN_SOURCE_GROUP "Generated Files")
set_property(GLOBAL PROPERTY AUTOGEN_TARGETS_FOLDER "Generated Files")

# --- Version from git tag ----------------------------------------------------
find_package(Git QUIET)
set(APP_VERSION "dev")
if(GIT_FOUND)
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" describe --tags --always --dirty
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        OUTPUT_VARIABLE _git_tag
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
    if(_git_tag)
        set(APP_VERSION "${_git_tag}")
    endif()
endif()
# Numeric form for places that require it (macOS bundle version): v1.2.3-4-gabc -> 1.2.3
if(APP_VERSION MATCHES "^v?([0-9]+([.][0-9]+)*)")
    set(APP_VERSION_NUMERIC "${CMAKE_MATCH_1}")
else()
    set(APP_VERSION_NUMERIC "0.0.0")
endif()
message(STATUS "App version: ${APP_VERSION} (${APP_VERSION_NUMERIC})")

# --- Core library (no widgets; unit tested) ----------------------------------
set(CORE_SOURCES
    src/util/Format.cpp
    src/util/ZipArchive.cpp
    src/util/ShellQuote.cpp
    src/adb/AdbClient.cpp
    src/adb/AdbLocator.cpp
    src/adb/AdbParsers.cpp
    src/esde/EsdeSystems.cpp
    src/esde/EsdeSettings.cpp
    src/esde/Gamelist.cpp
    src/esde/Collections.cpp
    src/library/RomGrouping.cpp
    src/library/LibraryScanner.cpp
    src/sync/DeviceState.cpp
    src/sync/SyncPlanner.cpp
    src/sync/MetadataBuilder.cpp
    src/sync/DeviceJob.cpp
    src/sync/SyncJob.cpp
    src/sync/TransferJob.cpp
    src/sync/ApkInstaller.cpp
    src/app/AppSettings.cpp
)
set(CORE_HEADERS
    src/util/Format.hpp
    src/util/ZipArchive.hpp
    src/util/ShellQuote.hpp
    src/adb/AdbClient.hpp
    src/adb/AdbLocator.hpp
    src/adb/AdbParsers.hpp
    src/adb/AdbTypes.hpp
    src/esde/EsdeSystems.hpp
    src/esde/EsdeSettings.hpp
    src/esde/Gamelist.hpp
    src/esde/Collections.hpp
    src/library/Library.hpp
    src/library/RomGrouping.hpp
    src/library/LibraryScanner.hpp
    src/sync/DeviceState.hpp
    src/sync/SyncPlanner.hpp
    src/sync/MetadataBuilder.hpp
    src/sync/DeviceJob.hpp
    src/sync/SyncJob.hpp
    src/sync/TransferJob.hpp
    src/sync/ApkInstaller.hpp
    src/app/AppSettings.hpp
)

add_library(erm_core STATIC ${CORE_SOURCES} ${CORE_HEADERS})
target_include_directories(erm_core PUBLIC "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(erm_core PUBLIC Qt6::Core Qt6::Network Qt6::Concurrent PRIVATE Qt6::CorePrivate)
target_compile_definitions(erm_core PUBLIC APP_VERSION="${APP_VERSION}" QT_NO_KEYWORDS)
set_target_properties(erm_core PROPERTIES FOLDER "Libraries")
if(MSVC)
    target_compile_options(erm_core PUBLIC /W4 /utf-8 /permissive- /wd4251)
else()
    target_compile_options(erm_core PUBLIC -Wall -Wextra)
endif()

# --- Application -------------------------------------------------------------
set(UI_SOURCES
    src/main.cpp
    src/ui/MainWindow.cpp
    src/ui/GameTableModel.cpp
    src/ui/GameFilterProxy.cpp
    src/ui/GameDetailsPanel.cpp
    src/ui/MediaCompareDialog.cpp
    src/ui/BusyDialog.cpp
    src/ui/SidebarTree.cpp
    src/ui/LibrarySetupDialog.cpp
    src/ui/SettingsDialog.cpp
    src/ui/DeviceManagerDialog.cpp
    src/ui/DevicePathsDialog.cpp
    src/ui/RemoteFolderDialog.cpp
    src/ui/SyncPreviewDialog.cpp
    src/ui/TransferProgressDialog.cpp
    src/ui/FileManagerWidget.cpp
    src/ui/AppsWidget.cpp
    src/ui/DeviceController.cpp
    src/ui/AppStyle.cpp
)
set(UI_HEADERS
    src/ui/MainWindow.hpp
    src/ui/GameTableModel.hpp
    src/ui/GameFilterProxy.hpp
    src/ui/GameDetailsPanel.hpp
    src/ui/MediaCompareDialog.hpp
    src/ui/BusyDialog.hpp
    src/ui/SidebarTree.hpp
    src/ui/LibrarySetupDialog.hpp
    src/ui/SettingsDialog.hpp
    src/ui/DeviceManagerDialog.hpp
    src/ui/DevicePathsDialog.hpp
    src/ui/RemoteFolderDialog.hpp
    src/ui/SyncPreviewDialog.hpp
    src/ui/TransferProgressDialog.hpp
    src/ui/FileManagerWidget.hpp
    src/ui/AppsWidget.hpp
    src/ui/DeviceController.hpp
    src/ui/AppStyle.hpp
)

qt_add_executable(${PROJECT_NAME} WIN32 MACOSX_BUNDLE ${UI_SOURCES} ${UI_HEADERS})
qt_add_resources(${PROJECT_NAME} "app_resources"
    PREFIX "/"
    BASE "src/resources"
    FILES src/resources/icons/app.png
)
if(WIN32)
    target_sources(${PROJECT_NAME} PRIVATE src/resources/app.rc)
elseif(APPLE)
    set(_icns "${CMAKE_SOURCE_DIR}/src/resources/icons/app.icns")
    set_source_files_properties(${_icns} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
    target_sources(${PROJECT_NAME} PRIVATE ${_icns})
endif()
target_link_libraries(${PROJECT_NAME} PRIVATE erm_core Qt6::Widgets Qt6::Gui)
set_target_properties(${PROJECT_NAME} PROPERTIES
    OUTPUT_NAME "ESDERomManager"
    MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.esderommanager"
    MACOSX_BUNDLE_BUNDLE_NAME "ESDE ROM Manager"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${APP_VERSION_NUMERIC}"
    MACOSX_BUNDLE_BUNDLE_VERSION "${APP_VERSION_NUMERIC}"
    MACOSX_BUNDLE_ICON_FILE "app.icns"
    FOLDER "Apps"
)

source_group("Core" FILES ${CORE_SOURCES} ${CORE_HEADERS})
source_group("UI" FILES ${UI_SOURCES} ${UI_HEADERS})

# --- Qt deployment -----------------------------------------------------------
# Copy the Qt runtime next to the exe so it runs straight from the build folder.
if(WIN32)
    get_target_property(_qmake_exe Qt6::qmake IMPORTED_LOCATION)
    get_filename_component(_qt_bin_dir "${_qmake_exe}" DIRECTORY)
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND "${_qt_bin_dir}/windeployqt.exe"
                --no-translations
                --no-compiler-runtime
                --no-opengl-sw
                --no-system-dxc-compiler
                --no-system-d3d-compiler
                --verbose 0
                "$<TARGET_FILE:${PROJECT_NAME}>"
        COMMENT "Deploying Qt runtime..."
    )
endif()

# `cmake --install` produces a self-contained, redistributable app folder/bundle.
include(GNUInstallDirs)
if(MSVC)
    # Ship the MSVC runtime DLLs so the zip runs on PCs without the VC++ redistributable.
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ${CMAKE_INSTALL_BINDIR})
    set(CMAKE_INSTALL_UCRT_LIBRARIES OFF)
    include(InstallRequiredSystemLibraries)
endif()
install(TARGETS ${PROJECT_NAME}
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
if(WIN32 OR APPLE)
    set(_deploy_options "")
    if(WIN32 AND Qt6_VERSION VERSION_GREATER_EQUAL 6.7)
        set(_deploy_options DEPLOY_TOOL_OPTIONS --no-opengl-sw --no-system-d3d-compiler --no-system-dxc-compiler --no-compiler-runtime)
    endif()
    qt_generate_deploy_app_script(
        TARGET ${PROJECT_NAME}
        OUTPUT_SCRIPT _deploy_script
        NO_TRANSLATIONS
        NO_UNSUPPORTED_PLATFORM_ERROR
        ${_deploy_options}
    )
    install(SCRIPT ${_deploy_script})
else()
    # Desktop integration; release builds turn this tree into an AppImage with linuxdeploy.
    install(FILES packaging/linux/esderommanager.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES src/resources/icons/app.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps
        RENAME esderommanager.png
    )
endif()

# --- Tests -------------------------------------------------------------------
if(ERM_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
