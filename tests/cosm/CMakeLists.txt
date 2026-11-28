# SPDX-License-Identifier: GPL-2.0-or-later
# Defeitos cosméticos da onda 17 (datas por idioma, ...). _chrome_test_env vem de tests/CMakeLists.txt.
add_executable(tst_cosmdates tst_cosmdates.cpp)
target_include_directories(tst_cosmdates PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_cosmdates PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME cosm-dates COMMAND tst_cosmdates)
set_tests_properties(cosm-dates PROPERTIES TIMEOUT 60 ENVIRONMENT "${_chrome_test_env};QT_SCALE_FACTOR=1")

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
