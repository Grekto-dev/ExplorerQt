# SPDX-License-Identifier: GPL-2.0-or-later
# Integration of wave 12 (docs/fidelity/integration.md, "Onda 12"): the boxes of L2 (delete / empty the Recycle Bin), L3 (rename / create) and L4
# (navigation / network errors) are ExplorerMessageBox (engine L1) and must NOT get a second frame from the generic-dialog filter of L5
# (ExplorerDialogSkin), nor a frame from L8's own ExplorerFramedDialog; contrast >= 4.5:1 measured on pixels with the REAL style sheet of the
# app (light and dark) in the new boxes, with the filters of L1 + L5 + L7 installed as in the application.
add_executable(tst_w12int tst_w12int.cpp)
target_compile_options(tst_w12int PRIVATE -fexceptions)
target_include_directories(tst_w12int PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/textfit)
target_link_libraries(tst_w12int PRIVATE pcmanfm-core Qt6::Test)
set(_w12int_env "EXPLORER_ICON_SET=fluent;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
foreach(_dpr IN ITEMS 1 2)
    add_test(NAME w12int-dpr-${_dpr} COMMAND tst_w12int)
    set_tests_properties(w12int-dpr-${_dpr} PROPERTIES TIMEOUT 240
        ENVIRONMENT "${_w12int_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr}")
endforeach()
