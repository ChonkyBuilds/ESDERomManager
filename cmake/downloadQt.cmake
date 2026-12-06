# Downloads a Qt SDK with aqtinstall (https://github.com/miurahr/aqtinstall).
#
# download_qt(<version> <modules> <host> <arch> <install_dir> <out_prefix_var>)
#   version     e.g. 6.9.1
#   modules     space separated extra modules ("" for qtbase only)
#   host        windows | linux | mac
#   arch        aqt arch name, e.g. win64_msvc2022_64, linux_gcc_64, clang_64
#   install_dir where aqt puts the SDK
#   out_prefix_var receives the Qt prefix (folder holding lib/cmake/Qt6)
#
# On Windows the standalone aqt.exe is downloaded, so no Python is required.
# On Linux/macOS an existing `aqt` executable or `python3 -m aqt` is used.

function(_erm_qt_prefix_dir QT_VERSION TARGET_ARCH INSTALL_DIR OUT_VAR)
    if(TARGET_ARCH MATCHES "^win64_(msvc.*)$")
        set(_sub "${CMAKE_MATCH_1}")
    elseif(TARGET_ARCH MATCHES "^win64_mingw")
        set(_sub "mingw_64")
    elseif(TARGET_ARCH STREQUAL "linux_gcc_64")
        set(_sub "gcc_64")
    elseif(TARGET_ARCH STREQUAL "linux_gcc_arm64")
        set(_sub "gcc_arm64")
    elseif(TARGET_ARCH STREQUAL "clang_64")
        set(_sub "macos")
    else()
        set(_sub "${TARGET_ARCH}")
    endif()
    set(${OUT_VAR} "${INSTALL_DIR}/${QT_VERSION}/${_sub}" PARENT_SCOPE)
endfunction()

function(download_qt QT_VERSION QT_MODULES TARGET_HOST TARGET_ARCH INSTALL_DIR OUT_PREFIX_VAR)
    _erm_qt_prefix_dir(${QT_VERSION} ${TARGET_ARCH} "${INSTALL_DIR}" _prefix)

    if(EXISTS "${_prefix}/lib/cmake/Qt6/Qt6Config.cmake")
        message(STATUS "Using previously downloaded Qt at ${_prefix}")
        set(${OUT_PREFIX_VAR} "${_prefix}" PARENT_SCOPE)
        return()
    endif()

    file(MAKE_DIRECTORY "${INSTALL_DIR}")

    if(CMAKE_HOST_WIN32)
        set(AQT_URL "https://github.com/miurahr/aqtinstall/releases/download/v3.3.0/aqt.exe")
        set(AQT_EXE "${INSTALL_DIR}/aqt.exe")
        if(NOT EXISTS "${AQT_EXE}")
            message(STATUS "Downloading aqt.exe from ${AQT_URL}...")
            file(DOWNLOAD "${AQT_URL}" "${AQT_EXE}" SHOW_PROGRESS STATUS _st LOG _log)
            list(GET _st 0 _code)
            if(NOT _code EQUAL 0)
                file(REMOVE "${AQT_EXE}")
                message(FATAL_ERROR "Failed to download aqt.exe: ${_log}")
            endif()
        endif()
        set(AQT_CMD "${AQT_EXE}")
    else()
        find_program(AQT_PROGRAM aqt)
        if(AQT_PROGRAM)
            set(AQT_CMD "${AQT_PROGRAM}")
        else()
            find_package(Python3 COMPONENTS Interpreter)
            if(NOT Python3_Interpreter_FOUND)
                message(FATAL_ERROR "Qt 6 was not found and neither `aqt` nor Python 3 is available to download it. "
                                    "Install Qt 6 and pass -DCMAKE_PREFIX_PATH=<qt prefix>.")
            endif()
            set(AQT_CMD "${Python3_EXECUTABLE}" -m aqt)
        endif()
    endif()

    set(_module_args "")
    if(NOT "${QT_MODULES}" STREQUAL "")
        separate_arguments(_mods UNIX_COMMAND "${QT_MODULES}")
        set(_module_args -m ${_mods})
    endif()

    message(STATUS "Downloading Qt ${QT_VERSION} (${TARGET_ARCH}) to ${INSTALL_DIR} ...")
    execute_process(
        COMMAND ${AQT_CMD} install-qt ${TARGET_HOST} desktop ${QT_VERSION} ${TARGET_ARCH} ${_module_args} --outputdir "${INSTALL_DIR}"
        WORKING_DIRECTORY "${INSTALL_DIR}"
        RESULT_VARIABLE _result
    )
    if(NOT _result EQUAL 0)
        message(FATAL_ERROR "aqt failed with exit code ${_result}")
    endif()

    set(${OUT_PREFIX_VAR} "${_prefix}" PARENT_SCOPE)
endfunction()
