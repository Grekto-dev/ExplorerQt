# SPDX-License-Identifier: GPL-2.0-or-later
# Wave 19 integration (trash x home x chrome x dialogs): the privacy switches of Opções de Pasta are wired to the Início page's store, the page
# lives with the new corner button / '···' / themed dialogs, the dark hover colours of the command bar are the measured ones.
add_executable(tst_w19int tst_w19int.cpp)
target_compile_options(tst_w19int PRIVATE -fexceptions)
set_target_properties(tst_w19int PROPERTIES AUTOUIC OFF)
target_include_directories(tst_w19int PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/common)
target_link_libraries(tst_w19int PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME w19int COMMAND tst_w19int)
set_tests_properties(w19int PROPERTIES TIMEOUT 300
    ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;QT_FONT_DPI=96;QT_SCALE_FACTOR=1;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
