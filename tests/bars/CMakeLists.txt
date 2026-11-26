# SPDX-License-Identifier: GPL-2.0-or-later
# Phase 8 / wave 4 "polish-bars": the group divider follows the widened navigation pane and the icons of the bars sit on the
# measured vertical centre (docs/fidelity/bars-alignment.md). One binary, run per icon set and per device pixel ratio.
add_executable(tst_bars tst_bars.cpp)
target_compile_options(tst_bars PRIVATE -fexceptions)
target_include_directories(tst_bars PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/common)
target_compile_definitions(tst_bars PRIVATE APP_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
target_link_libraries(tst_bars PRIVATE pcmanfm-core Qt6::Test)
set(_bars_env "QT_QPA_PLATFORM=offscreen;QT_FONT_DPI=96;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
set(_bars_sets fluent)
if(EXPLORER_ICON_THEME STREQUAL "clean")
    list(APPEND _bars_sets clean)
endif()
foreach(_set IN LISTS _bars_sets)
    foreach(_dpr IN ITEMS 1 1.5 2)
        string(REPLACE "." "" _tag "${_dpr}")
        add_test(NAME bars-${_set}-dpr${_tag} COMMAND tst_bars)
        set_tests_properties(bars-${_set}-dpr${_tag} PROPERTIES TIMEOUT 180
            ENVIRONMENT "EXPLORER_ICON_SET=${_set};QT_SCALE_FACTOR=${_dpr};${_bars_env}")
    endforeach()
endforeach()
