# SPDX-License-Identifier: GPL-2.0-or-later
# Defeitos cosméticos da onda 17 (datas por idioma, ...). _chrome_test_env vem de tests/CMakeLists.txt.
add_executable(tst_cosmdates tst_cosmdates.cpp)
target_include_directories(tst_cosmdates PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_cosmdates PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME cosm-dates COMMAND tst_cosmdates)
set_tests_properties(cosm-dates PROPERTIES TIMEOUT 60 ENVIRONMENT "${_chrome_test_env};QT_SCALE_FACTOR=1")

# Propriedades > Geral: legendas em UMA linha em pt-BR / en-US / en-GB, DPR 1 / 1,5 / 2 x fonte 100 / 120 / 150 %.
add_executable(tst_cosmprops tst_cosmprops.cpp)
target_compile_definitions(tst_cosmprops PRIVATE EXPLORER_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
target_include_directories(tst_cosmprops PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_cosmprops PRIVATE pcmanfm-core Qt6::Test)
foreach(_dpr IN ITEMS 1 1.5 2)
    foreach(_font IN ITEMS 1 1.2 1.5)
        add_test(NAME cosm-props-dpr${_dpr}-font${_font} COMMAND tst_cosmprops)
        set_tests_properties(cosm-props-dpr${_dpr}-font${_font} PROPERTIES TIMEOUT 120
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr};TEXTFIT_FONT_SCALE=${_font};QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
    endforeach()
endforeach()

# pcmanfm/desktopwindow.cpp is NOT part of the build (desktop mode is not wired: createDesktopWindow returns nullptr), so a typo in it is never
# seen by the compiler. This object library compiles it with -fsyntax-only (no object, no link) against a stub of the few LayerShellQt calls it
# makes, and the test below builds it: the file can no longer rot silently. EXCLUDE_FROM_ALL: only the test builds it.
add_library(desktopwindow_syntax OBJECT EXCLUDE_FROM_ALL ${PROJECT_SOURCE_DIR}/pcmanfm/desktopwindow.cpp)
set_target_properties(desktopwindow_syntax PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
target_include_directories(desktopwindow_syntax PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/stubs ${Qt6Gui_PRIVATE_INCLUDE_DIRS})
target_compile_options(desktopwindow_syntax PRIVATE -fsyntax-only)
target_link_libraries(desktopwindow_syntax PRIVATE pcmanfm-core)
add_test(NAME cosm-desktopwindow-syntax COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target desktopwindow_syntax)
set_tests_properties(cosm-desktopwindow-syntax PROPERTIES TIMEOUT 240)

# Menu de fundo da Lixeira / de uma pasta: nada de rótulo do libfm em inglês (Esvaziar Lixeira ...). Precisa da sessão privada (GVfs trash).
add_executable(tst_cosmmenu tst_cosmmenu.cpp)
target_compile_definitions(tst_cosmmenu PRIVATE EXPLORER_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
target_include_directories(tst_cosmmenu PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_cosmmenu PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME cosm-menu COMMAND tst_cosmmenu)
set_tests_properties(cosm-menu PROPERTIES TIMEOUT 120
    ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_FONT_DPI=96;QT_SCALE_FACTOR=1;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
