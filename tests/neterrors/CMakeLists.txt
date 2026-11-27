# SPDX-License-Identifier: GPL-2.0-or-later
# Lote L4 (docs/fidelity/net-errors.md): GIO errors -> the Windows 11 boxes measured in the VM. The pure mapping table, the boxes (Esc / X / Alt+F4,
# Continuar, Retry), a REAL tab (a folder without permission, a typed path that does not exist, several in a row, a remote scheme (opt-in: NETERRORS_REMOTE=1): one non-modal box per
# tab, the tab and the breadcrumb go back, nothing enters the history), the eject-in-use box of Este Computador, contrast >= 4.5:1 with the real style sheet
# (light and dark) and the text-fit matrix (DPR 1 / 1.5 / 2 x font 100 / 120 / 150 %). Captures go to $NETERRORS_SHOTS when it is set.
add_executable(tst_neterrors tst_neterrors.cpp)
target_compile_options(tst_neterrors PRIVATE -fexceptions)
target_include_directories(tst_neterrors PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/textfit)
target_compile_definitions(tst_neterrors PRIVATE EXPLORER_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
target_link_libraries(tst_neterrors PRIVATE pcmanfm-core Qt6::Test)
set(_neterrors_env "EXPLORER_ICON_SET=fluent;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
# Every entry runs on the virtual 1920x1080 LOGICAL px screen of tests/textfit (its offscreen config files).
foreach(_dpr IN ITEMS 1 1.5 2)
    add_test(NAME neterrors-dpr-${_dpr} COMMAND tst_neterrors)
    set_tests_properties(neterrors-dpr-${_dpr} PROPERTIES TIMEOUT 240
        ENVIRONMENT "${_neterrors_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr}")
endforeach()
foreach(_dpr IN ITEMS 1 1.5 2)
    foreach(_font IN ITEMS 1.2 1.5)
        add_test(NAME neterrors-textfit-dpr${_dpr}-font${_font} COMMAND tst_neterrors textFitMatrix boxesAreLegibleInLightAndDarkApps)
        set_tests_properties(neterrors-textfit-dpr${_dpr}-font${_font} PROPERTIES TIMEOUT 240
            ENVIRONMENT "${_neterrors_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr};TEXTFIT_FONT_SCALE=${_font}")
    endforeach()
endforeach()
