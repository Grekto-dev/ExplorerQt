# SPDX-License-Identifier: GPL-2.0-or-later
# Details pane (Alt+Shift+P) + "Details" button (phase 8, items 10 and 12). Real offscreen window at DPR 1, 1.5 and 2;
# Fluent forced. _chrome_test_env comes from tests/CMakeLists.txt.
add_executable(tst_explorerdetails tst_explorerdetails.cpp)
target_include_directories(tst_explorerdetails PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/textfit)
target_link_libraries(tst_explorerdetails PRIVATE pcmanfm-core Qt6::Test)
foreach(_dpr IN ITEMS 1 1.5 2)
    add_test(NAME explorer-details-dpr-${_dpr} COMMAND tst_explorerdetails)
    set_tests_properties(explorer-details-dpr-${_dpr} PROPERTIES TIMEOUT 240 ENVIRONMENT "${_chrome_test_env};QT_SCALE_FACTOR=${_dpr}")
endforeach()
