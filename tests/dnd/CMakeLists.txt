# SPDX-License-Identifier: GPL-2.0-or-later
# Wave 26: drag and drop onto folders (docs/fidelity/drag-drop.md). Light/dark inside the test; DPR 1, 1.5 and 2 through QT_SCALE_FACTOR.
add_executable(tst_dnd tst_dnd.cpp)
target_compile_options(tst_dnd PRIVATE -fexceptions)
target_compile_definitions(tst_dnd PRIVATE EXPLORER_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
target_include_directories(tst_dnd PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_dnd PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME explorer-dnd COMMAND tst_dnd)
set_tests_properties(explorer-dnd PROPERTIES TIMEOUT 150
    ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
foreach(_dpr IN ITEMS 1.5 2)
    add_test(NAME explorer-dnd-dpr-${_dpr} COMMAND tst_dnd)
    set_tests_properties(explorer-dnd-dpr-${_dpr} PROPERTIES TIMEOUT 200
        ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=${_dpr};QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
endforeach()
