find_package(Qt6 REQUIRED COMPONENTS Test)

function(erm_add_test TARGET_NAME)
    cmake_parse_arguments(ARG "" "" "SOURCES" ${ARGN})

    add_executable(${TARGET_NAME} ${ARG_SOURCES})
    target_link_libraries(${TARGET_NAME} PRIVATE erm_core Qt6::Test)
    add_test(NAME ${TARGET_NAME} COMMAND ${TARGET_NAME})
    set_target_properties(${TARGET_NAME} PROPERTIES FOLDER "Tests")

    if(WIN32)
        # Qt DLLs aren't on PATH by default; deploy them next to the test exe.
        add_custom_command(TARGET ${TARGET_NAME} POST_BUILD
            COMMAND "${_qt_bin_dir}/windeployqt.exe"
                    --no-translations
                    --no-compiler-runtime
                    --no-opengl-sw
                    --no-system-dxc-compiler
                    --no-system-d3d-compiler
                    --no-plugins
                    --verbose 0
                    "$<TARGET_FILE:${TARGET_NAME}>"
            COMMENT "Deploying Qt runtime for ${TARGET_NAME}..."
        )
    endif()
endfunction()

erm_add_test(test_esde SOURCES test_esde.cpp)
erm_add_test(test_grouping SOURCES test_grouping.cpp)
erm_add_test(test_adb_parsers SOURCES test_adb_parsers.cpp)
erm_add_test(test_sync SOURCES test_sync.cpp)
