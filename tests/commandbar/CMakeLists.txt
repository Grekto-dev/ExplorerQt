# SPDX-License-Identifier: GPL-2.0-or-later
# Wave 34: the command bar by nature of folder and selection. tst_commandbarmodel runs the pure rule (explorercommandbarmodel.*) over EVERY cell of the matrix
# measured on the Windows 11 VM (commandbar-by-folder.json = the source of truth, pinned by hash); the window tests (tst_commandbar) drive the real bar.
add_executable(tst_commandbarmodel tst_commandbarmodel.cpp)
target_compile_options(tst_commandbarmodel PRIVATE -fexceptions)
target_include_directories(tst_commandbarmodel PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_compile_definitions(tst_commandbarmodel PRIVATE COMMANDBAR_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(tst_commandbarmodel PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME commandbar-model COMMAND tst_commandbarmodel)
set_tests_properties(commandbar-model PROPERTIES TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
