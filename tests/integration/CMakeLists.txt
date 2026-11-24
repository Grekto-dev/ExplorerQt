# SPDX-License-Identifier: GPL-2.0-or-later
# Phase 8 integration: the points where the independently built branches meet in one real MainWindow
# (details x sidebar x Este Computador, classic menu width, address bar on computer:///, drive details, Propriedades window, text fit).
# _chrome_test_env comes from tests/CMakeLists.txt.
add_executable(tst_p8int tst_p8int.cpp)
target_compile_options(tst_p8int PRIVATE -fexceptions)
target_include_directories(tst_p8int PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/textfit)
target_link_libraries(tst_p8int PRIVATE pcmanfm-core Qt6::Test)
foreach(_dpr IN ITEMS 1 1.5 2)
    add_test(NAME explorer-p8int-dpr-${_dpr} COMMAND tst_p8int)
    set_tests_properties(explorer-p8int-dpr-${_dpr} PROPERTIES TIMEOUT 240 ENVIRONMENT "EXPLORER_ICON_SET=fluent;${_chrome_test_env};QT_SCALE_FACTOR=${_dpr}")
endforeach()
if(EXPLORER_ICON_THEME STREQUAL "clean")
    add_test(NAME explorer-p8int-clean COMMAND tst_p8int)
    set_tests_properties(explorer-p8int-clean PROPERTIES TIMEOUT 240 ENVIRONMENT "EXPLORER_ICON_SET=clean;${_chrome_test_env};QT_SCALE_FACTOR=1")
endif()
