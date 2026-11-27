# SPDX-License-Identifier: GPL-2.0-or-later
# Lot L3 (docs/fidelity/rename-inline.md): Novo > Pasta / Documento de Texto create at once and edit the name in the list; rename with the invalid-character
# balloon, the extension warning, the name-taken boxes and the file-system error boxes. Real MainWindow, list and editor, light / dark, DPR 1 / 1.5 / 2.
# Captures go to $RENAME_SHOTS when it is set.
add_executable(tst_rename tst_rename.cpp)
target_compile_options(tst_rename PRIVATE -fexceptions)
target_compile_definitions(tst_rename PRIVATE EXPLORER_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
target_include_directories(tst_rename PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/textfit)
target_link_libraries(tst_rename PRIVATE pcmanfm-core Qt6::Test)
set(_rename_env "EXPLORER_ICON_SET=fluent;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
foreach(_dpr IN ITEMS 1 1.5 2)
    add_test(NAME rename-dpr-${_dpr} COMMAND tst_rename)
    set_tests_properties(rename-dpr-${_dpr} PROPERTIES TIMEOUT 240
        ENVIRONMENT "${_rename_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr}")
endforeach()
# Text fit of the balloon and of the boxes at 120 % / 150 % fonts.
foreach(_dpr IN ITEMS 1 2)
    foreach(_font IN ITEMS 1.2 1.5)
        add_test(NAME rename-textfit-dpr${_dpr}-font${_font} COMMAND tst_rename textFitMatrix)
        set_tests_properties(rename-textfit-dpr${_dpr}-font${_font} PROPERTIES TIMEOUT 240
            ENVIRONMENT "${_rename_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr};TEXTFIT_FONT_SCALE=${_font}")
    endforeach()
endforeach()
