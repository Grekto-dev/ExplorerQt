# SPDX-License-Identifier: GPL-2.0-or-later
# "Este Computador" page (explorercomputerpage.*): measured geometry/colours/texts, behaviour, integration with the tab/history/search.
add_executable(tst_computer tst_computer.cpp)
target_compile_options(tst_computer PRIVATE -fexceptions)
target_include_directories(tst_computer PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/common)
target_compile_definitions(tst_computer PRIVATE APP_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
target_link_libraries(tst_computer PRIVATE pcmanfm-core Qt6::Test)
set(_computer_env "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;QT_FONT_DPI=96;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
# Fluent-pinned.
add_test(NAME explorer-computer COMMAND tst_computer)
set_tests_properties(explorer-computer PROPERTIES TIMEOUT 180 ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=1;${_computer_env}")
# Logical geometry and pixels at a fractional and a double device pixel ratio.
foreach(_dpr 1.5 2)
    string(REPLACE "." "" _tag "${_dpr}")
    add_test(NAME explorer-computer-dpr${_tag} COMMAND tst_computer
        metricsAreTheMeasuredOnes groupsAndTilesSitWhereTheWindowsFramesPutThem geometryAndPixelsHoldAtTheCurrentDevicePixelRatio
        longNamesAreElidedWithATooltipAndNeverOverflowTheTile everyModeLaysOutInsideTheViewWithoutOverlap)
    set_tests_properties(explorer-computer-dpr${_tag} PROPERTIES TIMEOUT 120 ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=${_dpr};${_computer_env}")
endforeach()

# Evidence helper for the Xephyr captures (simulated volumes); not registered as a test.
add_executable(computer_shot computer_shot.cpp)
target_include_directories(computer_shot PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(computer_shot PRIVATE pcmanfm-core)

# Right-click menus of This PC per kind of item and their actions, against stand-ins only (fake source, fake /etc + /sys, fake disk tool,
# fake UDisks2 on the private session bus).
add_executable(tst_volumemenu tst_volumemenu.cpp)
target_compile_options(tst_volumemenu PRIVATE -fexceptions)
target_include_directories(tst_volumemenu PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_volumemenu PRIVATE pcmanfm-core Qt6::Test Qt6::DBus)
if(EXPLORER_TEST_HOOKS)
    add_test(NAME explorer-volumemenu COMMAND tst_volumemenu)
    set_tests_properties(explorer-volumemenu PROPERTIES TIMEOUT 120 ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=1;${_computer_env}")
else()
    set_target_properties(tst_volumemenu PROPERTIES EXCLUDE_FROM_ALL ON)
endif()
