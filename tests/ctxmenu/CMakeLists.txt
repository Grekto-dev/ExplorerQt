# SPDX-License-Identifier: GPL-2.0-or-later
# Classic (Windows 10) context menus: layout, actions, pixels vs .state/p5/classic-ctx-20261121/*.png, persistence, keyboard.
add_executable(tst_ctxmenu tst_ctxmenu.cpp)
target_compile_options(tst_ctxmenu PRIVATE -fexceptions)
target_include_directories(tst_ctxmenu PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_compile_definitions(tst_ctxmenu PRIVATE
    CTXMENU_REFERENCE_DIR="${PROJECT_SOURCE_DIR}/.state/p5/classic-ctx-20261121"
    CTXMENU_REFERENCE_ALT="${PROJECT_SOURCE_DIR}/../../p5/classic-ctx-20261121")
target_link_libraries(tst_ctxmenu PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME explorer-ctxmenu COMMAND tst_ctxmenu)
set_tests_properties(explorer-ctxmenu PROPERTIES TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FONT_DPI=96;QT_SCALE_FACTOR=1;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
