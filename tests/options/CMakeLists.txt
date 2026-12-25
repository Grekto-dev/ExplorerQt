# SPDX-License-Identifier: GPL-2.0-or-later
find_program(DBUS_DAEMON dbus-daemon REQUIRED)
add_executable(tst_explorerfolderoptions tst_explorerfolderoptions.cpp)
target_link_libraries(tst_explorerfolderoptions PRIVATE pcmanfm-core Qt6::Test)
target_compile_definitions(tst_explorerfolderoptions PRIVATE
    OPTIONS_APP_BINARY="$<TARGET_FILE:explorerqt>"
    OPTIONS_DBUS_DAEMON="${DBUS_DAEMON}")
add_dependencies(tst_explorerfolderoptions explorerqt)
add_test(NAME explorer-folder-options COMMAND tst_explorerfolderoptions)
set_tests_properties(explorer-folder-options PROPERTIES TIMEOUT 45
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FONT_DPI=96;QT_SCALE_FACTOR=1;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")

# The look of the window against the measured Windows 11 property sheet (docs/fidelity/folder-options-look.md). The geometry and pixel slots read
# 100 % text and run at every DPR; the text slot runs in every language of the catalogues at 100 / 125 / 150 % text.
add_executable(tst_folderoptionslook tst_folderoptionslook.cpp)
set_target_properties(tst_folderoptionslook PROPERTIES AUTOUIC OFF)
target_include_directories(tst_folderoptionslook PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/textfit)
target_compile_definitions(tst_folderoptionslook PRIVATE APP_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
target_link_libraries(tst_folderoptionslook PRIVATE pcmanfm-core Qt6::Test)
set(_look_env "EXPLORER_ICON_SET=fluent;QT_FONT_DPI=96;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
foreach(_dpr IN ITEMS 1 1.5 2)
    set(_screen "offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json")
    add_test(NAME folderoptions-look-dpr${_dpr} COMMAND tst_folderoptionslook frameTabsAndButtonsAreTheMeasuredOnes generalPageIsTheMeasuredOne
        viewPageIsTheMeasuredOne searchPageIsTheMeasuredOne captionsHaveTheMeasuredWidths lightColoursAreTheMeasuredOnes theSheetFollowsTheSchemeWhileItIsOpen
        everyControlAnswersToTheMouse tabWalksThePageInReadingOrderAndTheArrowsWalkTheList theLinkToPreferencesIsOnTheFirstPageAndOpensThem
        mirroredSheetKeepsThePicturesBesideTheText statesHaveTheMeasuredColours theFocusLooksLikeWindows)
    set_tests_properties(folderoptions-look-dpr${_dpr} PROPERTIES TIMEOUT 120 ENVIRONMENT "${_look_env};QT_QPA_PLATFORM=${_screen};QT_SCALE_FACTOR=${_dpr}")
    foreach(_font IN ITEMS 1 1.25 1.5)
        add_test(NAME folderoptions-textfit-dpr${_dpr}-font${_font} COMMAND tst_folderoptionslook textFitsInEveryLanguage)
        set_tests_properties(folderoptions-textfit-dpr${_dpr}-font${_font} PROPERTIES TIMEOUT 600
            ENVIRONMENT "${_look_env};QT_QPA_PLATFORM=${_screen};QT_SCALE_FACTOR=${_dpr};TEXTFIT_FONT_SCALE=${_font}")
    endforeach()
endforeach()
