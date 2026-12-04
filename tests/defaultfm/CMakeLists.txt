# SPDX-License-Identifier: GPL-2.0-or-later
# Wave 49: "Gerenciador de arquivos padrão" (docs/fidelity/default-file-manager.md). Private HOME/XDG tree built by main() before the first GLib call, fake
# applications (nothing is started), the real mimeapps.list is never read. No test hook is used: the entries are also built in a Release configuration.
# The textfit entries run the box on its page in every state, light/dark, in every language of the catalogues and mirrored, at DPR 1 / 1.5 / 2 and
# font 100 / 120 / 150 %. Mouse-driven slots run in the DPR 1 entry (the offscreen device screen is 800x600).
add_executable(tst_defaultfm tst_defaultfm.cpp)
target_compile_options(tst_defaultfm PRIVATE -fexceptions)
set_target_properties(tst_defaultfm PROPERTIES AUTOUIC OFF)
target_include_directories(tst_defaultfm PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/textfit)
target_compile_definitions(tst_defaultfm PRIVATE APP_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
target_link_libraries(tst_defaultfm PRIVATE pcmanfm-core Qt6::Test)
set(_defaultfm_env "EXPLORER_ICON_SET=fluent;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
add_test(NAME defaultfm-dpr-1 COMMAND tst_defaultfm)
set_tests_properties(defaultfm-dpr-1 PROPERTIES TIMEOUT 600 LABELS "w49-defaultfm"
    ENVIRONMENT "${_defaultfm_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr1.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=1")
foreach(_dpr IN ITEMS 1 1.5 2)
    foreach(_font IN ITEMS 1 1.2 1.5)
        add_test(NAME defaultfm-textfit-dpr${_dpr}-font${_font} COMMAND tst_defaultfm textFitAllStates textFitInEveryLanguage aMirroredLayoutFits)
        set_tests_properties(defaultfm-textfit-dpr${_dpr}-font${_font} PROPERTIES TIMEOUT 900 LABELS "w49-defaultfm"
            ENVIRONMENT "${_defaultfm_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr};TEXTFIT_FONT_SCALE=${_font}")
    endforeach()
endforeach()
