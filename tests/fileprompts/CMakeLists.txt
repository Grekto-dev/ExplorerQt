# SPDX-License-Identifier: GPL-2.0-or-later
# Delete / Recycle Bin confirmations (batch L2, pcmanfm/explorerfileprompts.*): measured texts and geometry (M-B), the safety policy (nothing
# without an explicit Sim, Esc / X / Alt+F4 / Não never reach libfm, the 400 ms input shield, the settings), pt/en, light/dark, DPR 1 / 1.5 / 2
# and the text-fit sweep. Captures go to $FILEPROMPTS_SHOTS when it is set (docs/fidelity/message-boxes.md §11).
add_executable(tst_fileprompts tst_fileprompts.cpp)
target_compile_options(tst_fileprompts PRIVATE -fexceptions)
target_compile_definitions(tst_fileprompts PRIVATE EXPLORER_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
target_include_directories(tst_fileprompts PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/textfit)
target_link_libraries(tst_fileprompts PRIVATE pcmanfm-core Qt6::Test)
set(_fp_env "EXPLORER_ICON_SET=fluent;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
# the virtual 1920x1080 LOGICAL px screen of tests/textfit (see tests/msgbox/CMakeLists.txt)
foreach(_dpr IN ITEMS 1 1.5 2)
    add_test(NAME fileprompts-dpr-${_dpr} COMMAND tst_fileprompts)
    set_tests_properties(fileprompts-dpr-${_dpr} PROPERTIES TIMEOUT 240
        ENVIRONMENT "${_fp_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr}")
endforeach()
foreach(_dpr IN ITEMS 1 1.5 2)
    foreach(_font IN ITEMS 1 1.2 1.5)
        add_test(NAME fileprompts-textfit-dpr${_dpr}-font${_font} COMMAND tst_fileprompts textFit)
        set_tests_properties(fileprompts-textfit-dpr${_dpr}-font${_font} PROPERTIES TIMEOUT 240
            ENVIRONMENT "${_fp_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr};TEXTFIT_FONT_SCALE=${_font}")
    endforeach()
endforeach()
