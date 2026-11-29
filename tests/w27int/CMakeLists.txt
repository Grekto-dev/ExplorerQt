# SPDX-License-Identifier: GPL-2.0-or-later
# Wave 27 integration (name x widths x drag and drop x About): the stores of the migrated profile, the drop on a restored pane and columns,
# the debounces against the drag timers, and the live theme on the drag pieces and the About. main() plants a profile of the former name
# in a private HOME before the application starts, so the migration really runs.
add_executable(tst_w27int tst_w27int.cpp)
target_compile_options(tst_w27int PRIVATE -fexceptions)
target_compile_definitions(tst_w27int PRIVATE EXPLORER_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
set_target_properties(tst_w27int PROPERTIES AUTOUIC OFF)
target_include_directories(tst_w27int PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_w27int PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME explorer-w27int COMMAND tst_w27int)
set_tests_properties(explorer-w27int PROPERTIES TIMEOUT 300
    ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;QT_FONT_DPI=96;QT_SCALE_FACTOR=1;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
add_test(NAME w27-origin-unified COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tests/test_w27_origin.py)
