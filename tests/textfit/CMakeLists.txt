# SPDX-License-Identifier: GPL-2.0-or-later
# Text-fit sweep (phase 8 item 9): the same binary under the DPR x font-scale matrix; locale x theme loops inside.
add_executable(tst_textfit tst_textfit.cpp)
target_include_directories(tst_textfit PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_compile_definitions(tst_textfit PRIVATE EXPLORER_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
target_link_libraries(tst_textfit PRIVATE pcmanfm-core Qt6::Test)
# The offscreen screen is 800x600 physical by default, which turned "the window cannot grow any more" into a silent skip. The sweep runs on a
# virtual screen of 1920x1080 LOGICAL px at every DPR (a 1080p panel at 100 %, a QHD one at 150 %, a 4K one at 200 %), through the offscreen
# plugin's config file; a case that is still limited by the screen is named and capped in tst_textfit.cpp or it fails.
set(_screen_1 "1920,1080")
set(_screen_1.5 "2880,1620")
set(_screen_2 "3840,2160")
foreach(_dpr IN ITEMS 1 1.5 2)
    string(REPLACE "," ";" _wh "${_screen_${_dpr}}")
    list(GET _wh 0 _sw)
    list(GET _wh 1 _sh)
    set(_screen_cfg "${CMAKE_CURRENT_BINARY_DIR}/offscreen-dpr${_dpr}.json")
    file(WRITE "${_screen_cfg}" "{\"screens\": [{\"name\": \"textfit\", \"x\": 0, \"y\": 0, \"width\": ${_sw}, \"height\": ${_sh}, \"logicalDpi\": 96, \"logicalBaseDpi\": 96, \"dpr\": 1}]}\n")
    foreach(_font IN ITEMS 1 1.2 1.5)
        add_test(NAME textfit-dpr${_dpr}-font${_font} COMMAND tst_textfit)
        set_tests_properties(textfit-dpr${_dpr}-font${_font} PROPERTIES TIMEOUT 240
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen:configfile=${_screen_cfg};QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr};TEXTFIT_FONT_SCALE=${_font};QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
    endforeach()
endforeach()
