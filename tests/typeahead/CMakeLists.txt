# SPDX-License-Identifier: GPL-2.0-or-later
# Typing a letter in a folder selects the first item that starts with it (same letter again: the next one, different letters within 1 s: a prefix) and
# never opens the filter bar. Real MainWindow, real lists in the three view kinds.
add_executable(tst_typeahead tst_typeahead.cpp)
target_compile_options(tst_typeahead PRIVATE -fexceptions)
target_compile_definitions(tst_typeahead PRIVATE EXPLORER_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
target_include_directories(tst_typeahead PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_typeahead PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME typeahead-ui COMMAND tst_typeahead)
set_tests_properties(typeahead-ui PROPERTIES TIMEOUT 240
    ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH};QT_QPA_PLATFORM=offscreen")
