# SPDX-License-Identifier: GPL-2.0-or-later
# Preferences > Libraries (docs/fidelity/libraries.md): location, visibility, order and custom icon of the six user folders of the
# navigation pane, driven through the real page and checked on real windows. Private HOME/XDG (made by main()).
#   LIBRARIES_SHOTS=<dir>  writes the page (light/dark, pt and en), the confirmation box and a window with a custom icon.
# Both use the test hooks of ExplorerLibraries (EXPLORER_TEST_HOOKS): not built in a distributable (Release) configuration.
add_executable(tst_libraries tst_libraries.cpp)
target_compile_options(tst_libraries PRIVATE -fexceptions)
set_target_properties(tst_libraries PROPERTIES AUTOUIC OFF)
target_include_directories(tst_libraries PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/textfit)
target_compile_definitions(tst_libraries PRIVATE APP_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
target_link_libraries(tst_libraries PRIVATE pcmanfm-core Qt6::Test)
if(EXPLORER_TEST_HOOKS)
    add_test(NAME explorer-libraries COMMAND tst_libraries)
    set_tests_properties(explorer-libraries PROPERTIES TIMEOUT 400 ENVIRONMENT
        "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr1.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=1;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
else()
    set_target_properties(tst_libraries PROPERTIES EXCLUDE_FROM_ALL ON)
endif()
# A library on a mount that never answers (a real hung FUSE in a user namespace): the GUI must not wait on it anywhere; skipped without
# user namespaces.
add_executable(tst_libhung tst_libhung.cpp)
target_compile_options(tst_libhung PRIVATE -fexceptions)
target_include_directories(tst_libhung PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_compile_definitions(tst_libhung PRIVATE HUNG_FUSE_SCRIPT="${PROJECT_SOURCE_DIR}/tests/startup/hung_fuse_ns.py")
target_link_libraries(tst_libhung PRIVATE pcmanfm-core Qt6::Test)
set_target_properties(tst_libhung PROPERTIES ENABLE_EXPORTS ON)
if(EXPLORER_TEST_HOOKS)
    add_test(NAME explorer-libraries-hung COMMAND tst_libhung)
    set_tests_properties(explorer-libraries-hung PROPERTIES TIMEOUT 220 ENVIRONMENT
        "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
else()
    set_target_properties(tst_libhung PROPERTIES EXCLUDE_FROM_ALL ON)
endif()
