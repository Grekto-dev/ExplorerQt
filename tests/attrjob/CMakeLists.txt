# SPDX-License-Identifier: GPL-2.0-or-later
# M8 (review w12): the recursive "Somente leitura" of Propriedades off the GUI thread (docs/fidelity/properties-attributes-job.md): the walk (links, mount
# points, depth, failures, cancel), the real window (heartbeat, progress box, report, closing mid-run) and the boxes' look (contrast on pixels with the real
# style sheet in both themes, text fit at DPR 1 / 1.5 / 2 x font 100 / 120 / 150 %).
add_executable(tst_attrjob tst_attrjob.cpp)
target_compile_options(tst_attrjob PRIVATE -fexceptions)
target_include_directories(tst_attrjob PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/textfit)
target_link_libraries(tst_attrjob PRIVATE pcmanfm-core Qt6::Test)
set(_attr_env "QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
# everything (the big trees included) once, at DPR 1
add_test(NAME attrjob COMMAND tst_attrjob)
set_tests_properties(attrjob PROPERTIES TIMEOUT 240
    ENVIRONMENT "${_attr_env};QT_QPA_PLATFORM=offscreen;QT_FONT_DPI=96;QT_SCALE_FACTOR=1")
# the looks at the other pixel ratios
foreach(_dpr IN ITEMS 1.5 2)
    add_test(NAME attrjob-dpr-${_dpr} COMMAND tst_attrjob boxesAreLegibleWithTheRealStyleSheetInBothThemes theProgressBoxShowsBarCountAndTheNoRollbackNote)
    set_tests_properties(attrjob-dpr-${_dpr} PROPERTIES TIMEOUT 240
        ENVIRONMENT "${_attr_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr}")
endforeach()
foreach(_dpr IN ITEMS 1 1.5 2)
    foreach(_font IN ITEMS 1.2 1.5)
        add_test(NAME attrjob-textfit-dpr${_dpr}-font${_font} COMMAND tst_attrjob textFitMatrix)
        set_tests_properties(attrjob-textfit-dpr${_dpr}-font${_font} PROPERTIES TIMEOUT 240
            ENVIRONMENT "${_attr_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr};TEXTFIT_FONT_SCALE=${_font}")
    endforeach()
endforeach()
