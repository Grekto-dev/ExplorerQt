# SPDX-License-Identifier: GPL-2.0-or-later
# Windows 11 frame + controls for the generic dialogs (pcmanfm/explorerdialogskin.*, docs/fidelity/dialog-skin.md): frame on plain and app
# dialogs, Esc / Alt+F4 / X, focus order, modality, legibility on pixels with the real main-window style sheet (light + dark), the off switch,
# DPR 1 / 1.5 / 2 and the text-fit sweep (DPR x font scale). Captures of every window go to $DIALOGSKIN_SHOTS.
add_executable(tst_dialogskin tst_dialogskin.cpp)
target_compile_options(tst_dialogskin PRIVATE -fexceptions)
# ui_shortcuts.h are generated for pcmanfm-core (its autogen include dir is PUBLIC): this target must not run uic on them again.
set_target_properties(tst_dialogskin PROPERTIES AUTOUIC OFF)
target_include_directories(tst_dialogskin PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/textfit)
target_link_libraries(tst_dialogskin PRIVATE pcmanfm-core Qt6::Test)
target_compile_definitions(tst_dialogskin PRIVATE EXPLORER_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")   # FD-10: the measured file dialog is the English one
set(_dialogskin_env "EXPLORER_ICON_SET=fluent;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
foreach(_dpr IN ITEMS 1 1.5 2)
    add_test(NAME dialogskin-dpr-${_dpr} COMMAND tst_dialogskin)
    set_tests_properties(dialogskin-dpr-${_dpr} PROPERTIES TIMEOUT 240
        ENVIRONMENT "${_dialogskin_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr}")
endforeach()
foreach(_dpr IN ITEMS 1 1.5 2)
    foreach(_font IN ITEMS 1 1.2 1.5)
        add_test(NAME dialogskin-textfit-dpr${_dpr}-font${_font} COMMAND tst_dialogskin textFitMatrix)
        set_tests_properties(dialogskin-textfit-dpr${_dpr}-font${_font} PROPERTIES TIMEOUT 240
            ENVIRONMENT "${_dialogskin_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr};TEXTFIT_FONT_SCALE=${_font}")
    endforeach()
endforeach()
