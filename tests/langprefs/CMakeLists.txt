# SPDX-License-Identifier: GPL-2.0-or-later
# Wave 31: choosing ANOTHER interface language in Preferences > Idioma asks to restart the program (a box with "Reiniciar agora" / "Reiniciar depois",
# the default and Esc = later). The restart itself is replaced by a hook (EXPLORER_TEST_HOOKS builds only): the test process is never restarted. The
# textfit entries run the page and the box in light/dark, Portuguese and English, RTL, at DPR 1 / 1.5 / 2 and font 100 / 120 / 150 %.
add_executable(tst_langprefs tst_langprefs.cpp)
target_compile_options(tst_langprefs PRIVATE -fexceptions)
set_target_properties(tst_langprefs PROPERTIES AUTOUIC OFF)
target_include_directories(tst_langprefs PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/textfit)
target_compile_definitions(tst_langprefs PRIVATE APP_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
target_link_libraries(tst_langprefs PRIVATE pcmanfm-core Qt6::Test)
set(_langprefs_env "EXPLORER_ICON_SET=fluent;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
add_test(NAME langprefs-dpr-1 COMMAND tst_langprefs)
set_tests_properties(langprefs-dpr-1 PROPERTIES TIMEOUT 600 LABELS "w31-langprefs"
    ENVIRONMENT "${_langprefs_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr1.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=1")
foreach(_dpr IN ITEMS 1 1.5 2)
    foreach(_font IN ITEMS 1 1.2 1.5)
        add_test(NAME langprefs-textfit-dpr${_dpr}-font${_font} COMMAND tst_langprefs textFitMatrix aMirroredLayoutFits)
        set_tests_properties(langprefs-textfit-dpr${_dpr}-font${_font} PROPERTIES TIMEOUT 600 LABELS "w31-langprefs"
            ENVIRONMENT "${_langprefs_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr};TEXTFIT_FONT_SCALE=${_font}")
    endforeach()
endforeach()
