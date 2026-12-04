# SPDX-License-Identifier: GPL-2.0-or-later
# Phase 8 item 5: navigation-pane context menu tables per node type (REPORT §3.3 transcribed independently in the test).
add_executable(tst_navmenu tst_navmenu.cpp)
target_compile_options(tst_navmenu PRIVATE -fexceptions)
target_include_directories(tst_navmenu PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/common)
target_compile_definitions(tst_navmenu PRIVATE APP_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
target_link_libraries(tst_navmenu PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME explorer-navmenu COMMAND tst_navmenu)
set_tests_properties(explorer-navmenu PROPERTIES TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FONT_DPI=96;QT_SCALE_FACTOR=1;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
foreach(_dpr 1.5 2)
    string(REPLACE "." "" _tag "${_dpr}")
    add_test(NAME explorer-navmenu-dpr${_tag} COMMAND tst_navmenu menuWidthHeightAndIconsFollowTheClassicMechanism)
    set_tests_properties(explorer-navmenu-dpr${_tag} PROPERTIES TIMEOUT 120
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr};QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
endforeach()

# Item 11 (13 px above Início since wave 47, was 6) and item 7 (hand cursor) of the pane, at the fractional and 2x device pixel ratios.
foreach(_dpr 1.5 2)
    string(REPLACE "." "" _tag "${_dpr}")
    add_test(NAME nav-sidebar-dpr${_tag} COMMAND tst_nav firstRowStartsThirteenPixelsBelowThePaneTop inicioIsSevenPixelsLowerAndTheRestOfThePaneStaysPut hoveringAPlaceShowsThePointingHandWithoutUnderline)
    set_tests_properties(nav-sidebar-dpr${_tag} PROPERTIES TIMEOUT 90
        ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr};QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
endforeach()
