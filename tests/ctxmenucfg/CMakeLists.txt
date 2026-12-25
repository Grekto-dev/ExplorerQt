# SPDX-License-Identifier: GPL-2.0-or-later
# Context-menu customisation: model (schema, validation, migration, matching, commands, plan), store, engine, editor.
# Every suite runs under a private HOME/XDG (set by the test itself before any QStandardPaths use) and never touches a real profile.
set(_ctxcfg_env "QT_QPA_PLATFORM=offscreen;QT_FONT_DPI=96;QT_SCALE_FACTOR=1;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
add_executable(tst_menuconfig tst_menuconfig.cpp)
target_compile_options(tst_menuconfig PRIVATE -fexceptions)
target_include_directories(tst_menuconfig PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_menuconfig PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME menu-config-model COMMAND tst_menuconfig)
set_tests_properties(menu-config-model PROPERTIES TIMEOUT 60 ENVIRONMENT "${_ctxcfg_env}")

# Security regressions (behavioural: real processes, real file modes, real time)
add_executable(tst_menusec tst_menusec.cpp)
target_compile_options(tst_menusec PRIVATE -fexceptions)
target_include_directories(tst_menusec PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_menusec PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME menu-config-security COMMAND tst_menusec)
set_tests_properties(menu-config-security PROPERTIES TIMEOUT 180 ENVIRONMENT "${_ctxcfg_env}")

add_executable(tst_menuengine tst_menuengine.cpp)
target_compile_options(tst_menuengine PRIVATE -fexceptions)
target_include_directories(tst_menuengine PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_menuengine PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME menu-config-engine COMMAND tst_menuengine)
set_tests_properties(menu-config-engine PROPERTIES TIMEOUT 90 ENVIRONMENT "${_ctxcfg_env}")

add_executable(tst_menueditor tst_menueditor.cpp)
target_compile_options(tst_menueditor PRIVATE -fexceptions)
target_include_directories(tst_menueditor PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_menueditor PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME menu-config-editor COMMAND tst_menueditor)
set_tests_properties(menu-config-editor PROPERTIES TIMEOUT 120 ENVIRONMENT "${_ctxcfg_env}")
# the same window at fractional and double device pixel ratios
foreach(_dpr 1.5 2)
    string(REPLACE "." "" _tag "${_dpr}")
    add_test(NAME menu-config-editor-dpr${_tag} COMMAND tst_menueditor windowFitsAndPaintsInBothSchemes dragAndDropMovesWithTheModelRules)
    set_tests_properties(menu-config-editor-dpr${_tag} PROPERTIES TIMEOUT 120
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr};QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
endforeach()

# Real MainWindow + libfm menus: the stored configuration reaches the classic and the modern file/folder menus.
add_executable(tst_menuintegration tst_menuintegration.cpp)
target_compile_options(tst_menuintegration PRIVATE -fexceptions)
target_include_directories(tst_menuintegration PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_menuintegration PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME menu-config-integration COMMAND tst_menuintegration)
set_tests_properties(menu-config-integration PROPERTIES TIMEOUT 120 ENVIRONMENT "${_ctxcfg_env}")

# Custom commands under a battery of hostile inputs, run for real (recorder script: argv byte for byte, working folder, environment):
# names, selection sizes, argument limits, non-local items, filters, program problems, waiting, output, stdin, terminal, shell.
add_executable(tst_menucmd tst_menucmd.cpp)
target_compile_options(tst_menucmd PRIVATE -fexceptions)
target_include_directories(tst_menucmd PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_menucmd PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME menu-config-commands COMMAND tst_menucmd)
set_tests_properties(menu-config-commands PROPERTIES TIMEOUT 240 ENVIRONMENT "${_ctxcfg_env}")

# The editor in front of the Preferences it was asked from, as a real window manager stacks them (private Xephyr + metacity; skipped without a display).
add_test(NAME menu-editor-front-xephyr COMMAND ${CMAKE_COMMAND} -E env "EXPLORER_BINARY=$<TARGET_FILE:explorerqt>"
    ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tests/test_menu_editor_front_xephyr.py)
set_tests_properties(menu-editor-front-xephyr PROPERTIES TIMEOUT 180 SKIP_RETURN_CODE 77 ENVIRONMENT "LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
