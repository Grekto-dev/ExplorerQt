# SPDX-License-Identifier: GPL-2.0-or-later
# Wave 34: the command bar by nature of folder and selection. tst_commandbarmodel runs the pure rule (explorercommandbarmodel.*) over EVERY cell of the matrix
# measured on the Windows 11 VM (commandbar-by-folder.json = the source of truth, pinned by hash); the window tests (tst_commandbar) drive the real bar.
add_executable(tst_commandbarmodel tst_commandbarmodel.cpp)
target_compile_options(tst_commandbarmodel PRIVATE -fexceptions)
target_include_directories(tst_commandbarmodel PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_compile_definitions(tst_commandbarmodel PRIVATE COMMANDBAR_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(tst_commandbarmodel PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME commandbar-model COMMAND tst_commandbarmodel)
set_tests_properties(commandbar-model PROPERTIES TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")

add_executable(tst_commandbar tst_commandbar.cpp)
target_compile_options(tst_commandbar PRIVATE -fexceptions)
target_include_directories(tst_commandbar PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_compile_definitions(tst_commandbar PRIVATE COMMANDBAR_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
target_link_libraries(tst_commandbar PRIVATE pcmanfm-core Qt6::Test)
set(_cb_env "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;QT_FONT_DPI=96;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
add_test(NAME commandbar-window COMMAND tst_commandbar)
set_tests_properties(commandbar-window PROPERTIES TIMEOUT 300 ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=1;${_cb_env}")
# geometry (no overlap, everything inside the bar) at a fractional and a double device pixel ratio
foreach(_dpr 1.5 2)
    string(REPLACE "." "" _tag "${_dpr}")
    add_test(NAME commandbar-window-dpr${_tag} COMMAND tst_commandbar noOverlapAndEverythingInsideTheBar anImageGetsDefinirComoFundoAndGirar
        aCommandIsInTheMoreMenuOnlyWhenItDoesNotFit theBarFollowsTheLengthOfTheLabels)
    set_tests_properties(commandbar-window-dpr${_tag} PROPERTIES TIMEOUT 300 ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=${_dpr};${_cb_env}")
endforeach()

# Wave 35: "Ejetar" (removable media). FAKE sources only (explorerSetComputerSourceFactory): no volume of the machine is mounted, unmounted or ejected.
add_executable(tst_commandbareject tst_commandbareject.cpp)
target_compile_options(tst_commandbareject PRIVATE -fexceptions)
target_include_directories(tst_commandbareject PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_commandbareject PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME commandbar-eject COMMAND tst_commandbareject)
set_tests_properties(commandbar-eject PROPERTIES TIMEOUT 300 ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=1;${_cb_env}")

# The user's request for Ejetar (14 px more padding on the left): pixel scan of the bar at the three device pixel ratios.
foreach(_dpr 1 1.5 2)
    string(REPLACE "." "" _tag "${_dpr}")
    add_test(NAME commandbar-eject-padding-dpr${_tag} COMMAND tst_commandbareject ejetarHasTheLeftPaddingTheUserAskedFor)
    set_tests_properties(commandbar-eject-padding-dpr${_tag} PROPERTIES TIMEOUT 300
        ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=${_dpr};${_cb_env}")
endforeach()
