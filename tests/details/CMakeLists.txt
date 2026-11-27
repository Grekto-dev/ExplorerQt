# SPDX-License-Identifier: GPL-2.0-or-later
# Painel de detalhes (Alt+Shift+P) + botão "Detalhes" (fase 8, itens 10 e 12). Janela real offscreen em DPR 1, 1,5 e 2;
# Fluent forçado. _chrome_test_env vem de tests/CMakeLists.txt.
add_executable(tst_explorerdetails tst_explorerdetails.cpp)
target_include_directories(tst_explorerdetails PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/textfit)
target_link_libraries(tst_explorerdetails PRIVATE pcmanfm-core Qt6::Test)
foreach(_dpr IN ITEMS 1 1.5 2)
    add_test(NAME explorer-details-dpr-${_dpr} COMMAND tst_explorerdetails)
    set_tests_properties(explorer-details-dpr-${_dpr} PROPERTIES TIMEOUT 240 ENVIRONMENT "${_chrome_test_env};QT_SCALE_FACTOR=${_dpr}")
endforeach()
