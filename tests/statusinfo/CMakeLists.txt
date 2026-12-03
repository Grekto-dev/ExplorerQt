# SPDX-License-Identifier: GPL-2.0-or-later
# Wave 5 / item B: the optional centred status-bar text (item count + free space of the drive): text, centre of the WINDOW in pixels at three
# widths and three device pixel ratios, free space on a worker thread (debounce, stale answers, virtual folders), no overlap with the mode buttons.
add_executable(tst_statusinfo tst_statusinfo.cpp)
target_compile_options(tst_statusinfo PRIVATE -fexceptions)
target_include_directories(tst_statusinfo PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_statusinfo PRIVATE pcmanfm-core Qt6::Test)
set(_si_env "QT_QPA_PLATFORM=offscreen;QT_FONT_DPI=96;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
foreach(_dpr IN ITEMS 1 1.5 2)
    string(REPLACE "." "" _tag "${_dpr}")
    add_test(NAME statusinfo-dpr${_tag} COMMAND tst_statusinfo)
    set_tests_properties(statusinfo-dpr${_tag} PROPERTIES TIMEOUT 120
        ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=${_dpr};${_si_env}")
endforeach()

# The same centring with the shadow margin of the composited X11 chrome (forced on offscreen): the centre must stay the one of the VISIBLE window.
foreach(_dpr IN ITEMS 1 2)
    string(REPLACE "." "" _tag "${_dpr}")
    add_test(NAME statusinfo-shadow-dpr${_tag} COMMAND tst_statusinfo centredOnTheWholeWindow staysCentredWhileTheWindowIsResized aNarrowBarElidesInTheMiddleWithATooltip)
    set_tests_properties(statusinfo-shadow-dpr${_tag} PROPERTIES TIMEOUT 120
        ENVIRONMENT "EXPLORER_WINDOW_CHROME=translucent;EXPLORER_WINDOW_SHADOW=1;EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=${_dpr};${_si_env}")
endforeach()

# One selected file is ONE item (the libfm view can hand out one entry per selected column of a row): the "N itens selecionados  <size>" of the bar, the
# page's selection and what Copy / Delete receive, per view mode and per way of selecting. Real mouse clicks: DPR 1 only (the DPR 1.5/2 offscreen screen is 800x600 device px).
add_executable(tst_selectioncount tst_selectioncount.cpp)
target_compile_options(tst_selectioncount PRIVATE -fexceptions)
target_include_directories(tst_selectioncount PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_selectioncount PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME statusinfo-selection COMMAND tst_selectioncount)
set_tests_properties(statusinfo-selection PROPERTIES TIMEOUT 300
    ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=1;${_si_env}")
