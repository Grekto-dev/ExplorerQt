# SPDX-License-Identifier: GPL-2.0-or-later
add_executable(tst_explorerfolderoptions tst_explorerfolderoptions.cpp)
target_link_libraries(tst_explorerfolderoptions PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME explorer-folder-options COMMAND tst_explorerfolderoptions)
set_tests_properties(explorer-folder-options PROPERTIES TIMEOUT 45
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FONT_DPI=96;QT_SCALE_FACTOR=1;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")

# Instalação pessoal opcional dos ícones Folder11 (servidor HTTP local, HOME/XDG privados criados no próprio main()).
find_package(Qt6Network ${QT_MINIMUM_VERSION} REQUIRED)
add_executable(tst_folder11install tst_folder11install.cpp)
target_include_directories(tst_folder11install PRIVATE ${PROJECT_SOURCE_DIR}/tests/icons)
target_link_libraries(tst_folder11install PRIVATE pcmanfm-core Qt6::Test Qt6::Network)
add_test(NAME folder11-install-ui COMMAND tst_folder11install)
set_tests_properties(folder11-install-ui PROPERTIES TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;QT_FONT_DPI=96;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
# O C++ e scripts/folder11-install-personal.py precisam ter exatamente os mesmos commit, caminhos e SHA-256.
add_test(NAME folder11-pins-match-script COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_folder11_pins.py)
