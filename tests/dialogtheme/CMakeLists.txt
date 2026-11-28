# SPDX-License-Identifier: GPL-2.0-or-later
# Wave 19: every dialog follows the application's light/dark scheme (Preferências, Opções de Pasta, the Qt/libfm ones included): rounded frame,
# X in the theme, Windows' button order, legibility on pixels, live theme change, DPR 1 / 1.5 / 2 and the text-fit sweep (DPR x font scale).
add_executable(tst_dialogtheme tst_dialogtheme.cpp)
target_compile_options(tst_dialogtheme PRIVATE -fexceptions)
set_target_properties(tst_dialogtheme PROPERTIES AUTOUIC OFF)
target_include_directories(tst_dialogtheme PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/textfit)
target_link_libraries(tst_dialogtheme PRIVATE pcmanfm-core Qt6::Test)
set(_dialogtheme_env "EXPLORER_ICON_SET=fluent;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
foreach(_dpr IN ITEMS 1 1.5 2)
    add_test(NAME dialogtheme-dpr-${_dpr} COMMAND tst_dialogtheme)
    set_tests_properties(dialogtheme-dpr-${_dpr} PROPERTIES TIMEOUT 600
        ENVIRONMENT "${_dialogtheme_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr}")
endforeach()
foreach(_dpr IN ITEMS 1 1.5 2)
    foreach(_font IN ITEMS 1 1.2 1.5)
        add_test(NAME dialogtheme-textfit-dpr${_dpr}-font${_font} COMMAND tst_dialogtheme textFitMatrix)
        set_tests_properties(dialogtheme-textfit-dpr${_dpr}-font${_font} PROPERTIES TIMEOUT 600
            ENVIRONMENT "${_dialogtheme_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr};TEXTFIT_FONT_SCALE=${_font}")
    endforeach()
endforeach()
