# SPDX-License-Identifier: GPL-2.0-or-later
# The Windows 11 "Novo" submenu (docs/fidelity/new-menu.md): rows/icons in the modern + classic context menu and on the command bar, the files each
# row creates (valid BMP, empty ZIP), numbering, planted links, read-only folders, the "Criar Atalho" dialog, templates, English catalogue.
# Uses the browse hook of the shortcut dialog: built only with EXPLORER_TEST_HOOKS.
if(EXPLORER_TEST_HOOKS)
    add_executable(tst_newmenu tst_newmenu.cpp)
    target_compile_options(tst_newmenu PRIVATE -fexceptions)
    target_include_directories(tst_newmenu PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
    target_compile_definitions(tst_newmenu PRIVATE APP_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
    target_link_libraries(tst_newmenu PRIVATE pcmanfm-core Qt6::Test)
    add_test(NAME newmenu COMMAND tst_newmenu)
    set_tests_properties(newmenu PROPERTIES TIMEOUT 300
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FONT_DPI=96;QT_SCALE_FACTOR=1;EXPLORER_ICON_SET=fluent;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
endif()
