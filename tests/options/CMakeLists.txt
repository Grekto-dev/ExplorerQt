# SPDX-License-Identifier: GPL-2.0-or-later
add_executable(tst_explorerfolderoptions tst_explorerfolderoptions.cpp)
target_link_libraries(tst_explorerfolderoptions PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME explorer-folder-options COMMAND tst_explorerfolderoptions)
set_tests_properties(explorer-folder-options PROPERTIES TIMEOUT 45
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FONT_DPI=96;QT_SCALE_FACTOR=1;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
