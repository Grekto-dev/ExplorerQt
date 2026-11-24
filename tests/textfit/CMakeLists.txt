# SPDX-License-Identifier: GPL-2.0-or-later
# Text-fit sweep (phase 8 item 9): the same binary under the DPR x font-scale matrix; locale x theme loops inside.
add_executable(tst_textfit tst_textfit.cpp)
target_include_directories(tst_textfit PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_compile_definitions(tst_textfit PRIVATE EXPLORER_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
target_link_libraries(tst_textfit PRIVATE pcmanfm-core Qt6::Test)
foreach(_dpr IN ITEMS 1 1.5 2)
    foreach(_font IN ITEMS 1 1.2 1.5)
        add_test(NAME textfit-dpr${_dpr}-font${_font} COMMAND tst_textfit)
        set_tests_properties(textfit-dpr${_dpr}-font${_font} PROPERTIES TIMEOUT 240
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr};TEXTFIT_FONT_SCALE=${_font};QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
    endforeach()
endforeach()
