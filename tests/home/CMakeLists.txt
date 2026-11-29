# SPDX-License-Identifier: GPL-2.0-or-later
# "Início" page (explorerhome*.cpp): measured geometry/colours/contrast, behaviour, store, xbel reader, window integration.
add_executable(tst_home tst_home.cpp)
target_compile_options(tst_home PRIVATE -fexceptions)
target_include_directories(tst_home PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/common)
target_compile_definitions(tst_home PRIVATE APP_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
target_link_libraries(tst_home PRIVATE pcmanfm-core Qt6::Test)
set(_home_env "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;QT_FONT_DPI=96;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
# Fluent-pinned.
add_test(NAME explorer-home COMMAND tst_home)
set_tests_properties(explorer-home PROPERTIES TIMEOUT 240 ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=1;${_home_env}")
# Geometry and pixels at a fractional and a double device pixel ratio.
foreach(_dpr 1.5 2)
    string(REPLACE "." "" _tag "${_dpr}")
    add_test(NAME explorer-home-dpr${_tag} COMMAND tst_home
        geometryIsTheMeasuredOne darkPixelsMatchTheFrames lightPixelsMatchTheFrames textContrastIsAtLeast4_5InBothThemes
        fewerColumnsOnANarrowViewAndNoHorizontalScroll everyItemFitsAtLargeFontAndDprWithoutOverlap rowsShowNameLocationAndDate)
    set_tests_properties(explorer-home-dpr${_tag} PROPERTIES TIMEOUT 180 ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=${_dpr};${_home_env}")
endforeach()
# Wave 22: the "Filtro" button / popup / page filter of Início (measured on the VM), DPR 1 / 1.5 / 2.
add_executable(tst_homefilter tst_homefilter.cpp)
target_compile_options(tst_homefilter PRIVATE -fexceptions)
target_include_directories(tst_homefilter PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_compile_definitions(tst_homefilter PRIVATE APP_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
target_link_libraries(tst_homefilter PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME explorer-home-filter COMMAND tst_homefilter)
set_tests_properties(explorer-home-filter PROPERTIES TIMEOUT 240 ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=1;${_home_env}")
foreach(_dpr 1.5 2)
    string(REPLACE "." "" _tag "${_dpr}")
    add_test(NAME explorer-home-filter-dpr${_tag} COMMAND tst_homefilter theItemsAndTheTypeMatching theButtonMatchesTheMeasuredPixels theMenuMatchesTheMeasuredPixels)
    set_tests_properties(explorer-home-filter-dpr${_tag} PROPERTIES TIMEOUT 180 ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=${_dpr};${_home_env}")
endforeach()
