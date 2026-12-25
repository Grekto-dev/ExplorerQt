# SPDX-License-Identifier: GPL-2.0-or-later
# Classic (Windows 10) context menus: layout, actions, pixels vs .state/p5/classic-ctx-20261121/*.png, persistence, keyboard.
add_executable(tst_ctxmenu tst_ctxmenu.cpp)
target_compile_options(tst_ctxmenu PRIVATE -fexceptions)
target_include_directories(tst_ctxmenu PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/common)
target_compile_definitions(tst_ctxmenu PRIVATE
    APP_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm"
    CTXMENU_REFERENCE_DIR="${PROJECT_SOURCE_DIR}/.state/p5/classic-ctx-20261121"
    CTXMENU_REFERENCE_ALT="${PROJECT_SOURCE_DIR}/../../p5/classic-ctx-20261121"
    CTXMENU_SIDEBAR_REFERENCE_DIR="${PROJECT_SOURCE_DIR}/.state/p8/ref/menus"
    CTXMENU_SIDEBAR_REFERENCE_ALT="${PROJECT_SOURCE_DIR}/../../p8/ref/menus")
target_link_libraries(tst_ctxmenu PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME explorer-ctxmenu COMMAND tst_ctxmenu)
set_tests_properties(explorer-ctxmenu PROPERTIES TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FONT_DPI=96;QT_SCALE_FACTOR=1;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")

# Width/text-origin/icon-column checks at fractional and double device pixel ratios (logical px must not change, the grab is dpr x larger).
foreach(_dpr 1.5 2)
    string(REPLACE "." "" _tag "${_dpr}")
    add_test(NAME explorer-ctxmenu-dpr${_tag} COMMAND tst_ctxmenu
        widthFollowsTheMeasuredWindowsFormula realMenusAreAsNarrowAsTheWindowsFormula textOriginAndIconColumnStayAtTheWindowsPositions
        hoveredSubmenusAreShownWholeFromTheFirstFrame)
    set_tests_properties(explorer-ctxmenu-dpr${_tag} PROPERTIES TIMEOUT 120
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr};QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
endforeach()

# Popups opened on a second monitor are shown whole the first time (offscreen with two screens).
add_test(NAME explorer-ctxmenu-second-monitor COMMAND tst_ctxmenu
    popupsOnASecondMonitorAreShownWholeTheFirstTime otherMenusOnASecondMonitorAreShownWholeTheFirstTime)
set_tests_properties(explorer-ctxmenu-second-monitor PROPERTIES TIMEOUT 180
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;CTXMENU_TWO_SCREENS=1;QT_FONT_DPI=96;QT_SCALE_FACTOR=1;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")

# Send to > Compressed (zipped) folder / Compress to > ZIP file: the app's own zip (system zip tool), not the configured archiver (file-roller
# missing on a clean system made the row do nothing). Archives read back with Python's zipfile.
add_executable(tst_sendzip tst_sendzip.cpp)
target_compile_options(tst_sendzip PRIVATE -fexceptions)
target_include_directories(tst_sendzip PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_sendzip PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME sendto-zip COMMAND tst_sendzip)
set_tests_properties(sendto-zip PROPERTIES TIMEOUT 180 SKIP_RETURN_CODE 77
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FONT_DPI=96;QT_SCALE_FACTOR=1;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")

# Which rows a right click shows, by place and by kind of item (real windows, real right clicks).
if(EXPLORER_TEST_HOOKS)
    add_executable(tst_menumatrix tst_menumatrix.cpp)
    target_include_directories(tst_menumatrix PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
    target_compile_definitions(tst_menumatrix PRIVATE MENUMATRIX_FIXTURE="${CMAKE_CURRENT_SOURCE_DIR}/windows-menus.json")
    target_link_libraries(tst_menumatrix PRIVATE pcmanfm-core Qt6::Test)
    add_test(NAME explorer-ctxmenu-matrix COMMAND tst_menumatrix)
    set_tests_properties(explorer-ctxmenu-matrix PROPERTIES TIMEOUT 300
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FONT_DPI=96;QT_SCALE_FACTOR=1;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
    # the Recycle Bin (its menus, and what Delete really takes there), in a private session with its own gvfsd-trash
    add_test(NAME explorer-ctxmenu-matrix-trash COMMAND ${PROJECT_SOURCE_DIR}/tests/nav/run-trashlive.sh $<TARGET_FILE:tst_menumatrix> trash deleteTakesTheItemUnderThePointer)
    set_tests_properties(explorer-ctxmenu-matrix-trash PROPERTIES TIMEOUT 120
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FONT_DPI=96;QT_SCALE_FACTOR=1;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
endif()
