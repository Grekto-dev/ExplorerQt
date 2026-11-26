# SPDX-License-Identifier: GPL-2.0-or-later
# Windows 11 message-box engine (pcmanfm/explorermessagebox.*): spec rules, frame and button pixels, severity icons, keyboard, the application-wide
# filter over real QMessageBox objects, and the text-fit sweep (DPR 1 / 1.5 / 2 x font 100 / 120 / 150 %). Captures of every severity x button
# set x light/dark go to $MSGBOX_SHOTS when it is set (docs/fidelity/message-boxes.md).
add_executable(tst_msgbox tst_msgbox.cpp)
target_compile_options(tst_msgbox PRIVATE -fexceptions)
target_include_directories(tst_msgbox PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/textfit)
target_link_libraries(tst_msgbox PRIVATE pcmanfm-core Qt6::Test)
set(_msgbox_env "EXPLORER_ICON_SET=fluent;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
# Every entry runs on the virtual 1920x1080 LOGICAL px screen of tests/textfit (its offscreen config files; the plugin's default 800x600
# physical screen is 400 px wide at 200 % and no real display is that small).
foreach(_dpr IN ITEMS 1 1.5 2)
    add_test(NAME msgbox-dpr-${_dpr} COMMAND tst_msgbox)
    set_tests_properties(msgbox-dpr-${_dpr} PROPERTIES TIMEOUT 180
        ENVIRONMENT "${_msgbox_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr}")
endforeach()
# The text-fit sweep (DPR x font scale).
foreach(_dpr IN ITEMS 1 1.5 2)
    foreach(_font IN ITEMS 1 1.2 1.5)
        add_test(NAME msgbox-textfit-dpr${_dpr}-font${_font} COMMAND tst_msgbox textFitMatrix)
        set_tests_properties(msgbox-textfit-dpr${_dpr}-font${_font} PROPERTIES TIMEOUT 240
            ENVIRONMENT "${_msgbox_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr};TEXTFIT_FONT_SCALE=${_font}")
    endforeach()
endforeach()

# Optional: a dressed QMessageBox on a PRIVATE nested Xephyr with a real window manager (`-DEXPLORER_X11_TESTS=ON`, `ctest -L x11`): metacity without a
# compositor (opaque + mask) and muffin with one (ARGB + the 24 px shadow margin). The probe is a throwaway executable. Absent tools => skipped (77).
if(EXPLORER_X11_TESTS)
    add_executable(msgbox_probe msgbox_probe.cpp)
    target_include_directories(msgbox_probe PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
    target_link_libraries(msgbox_probe PRIVATE pcmanfm-core)
    foreach(_wm none compositor)
        add_test(NAME msgbox-x11-${_wm} COMMAND ${PROJECT_SOURCE_DIR}/tests/run_msgbox_x11.sh $<TARGET_FILE:msgbox_probe> ${_wm} ${CMAKE_BINARY_DIR}/msgbox-x11-${_wm})
        set_tests_properties(msgbox-x11-${_wm} PROPERTIES LABELS "x11;optional" TIMEOUT 300 SKIP_RETURN_CODE 77 RUN_SERIAL TRUE
            ENVIRONMENT "LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
    endforeach()
    # The 4 icons x 4 button sets x light / dark application on a compositor: captures + the initial-focus check of every box.
    add_test(NAME msgbox-x11-matrix COMMAND ${PROJECT_SOURCE_DIR}/tests/run_msgbox_x11.sh $<TARGET_FILE:msgbox_probe> compositor ${CMAKE_BINARY_DIR}/msgbox-x11-matrix)
    set_tests_properties(msgbox-x11-matrix PROPERTIES LABELS "x11;optional" TIMEOUT 600 SKIP_RETURN_CODE 77 RUN_SERIAL TRUE
        ENVIRONMENT "MSGBOX_MATRIX=1;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
endif()
