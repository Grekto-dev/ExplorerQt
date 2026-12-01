# SPDX-License-Identifier: GPL-2.0-or-later
# Batch L8 / L9 (docs/fidelity/dialogs-l8.md): the frame of the Properties sub-dialogs, the Windows 11 application chooser, "Confirmar Alterações de
# Atributo" and the context-menu editor's windows: frame / move / close / focus, texts, legibility on pixels with the real style sheet in both
# themes, and the text-fit sweep (DPR 1 / 1.5 / 2 x font 100 / 120 / 150 %).
add_executable(tst_dialogs tst_dialogs.cpp)
target_compile_options(tst_dialogs PRIVATE -fexceptions)
target_include_directories(tst_dialogs PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/textfit)
target_link_libraries(tst_dialogs PRIVATE pcmanfm-core Qt6::Test)
set(_dialogs_env "QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
foreach(_dpr IN ITEMS 1 1.5 2)
    add_test(NAME dialogs-dpr-${_dpr} COMMAND tst_dialogs)
    set_tests_properties(dialogs-dpr-${_dpr} PROPERTIES TIMEOUT 240
        ENVIRONMENT "${_dialogs_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr}")
endforeach()
foreach(_dpr IN ITEMS 1 1.5 2)
    foreach(_font IN ITEMS 1.2 1.5)
        add_test(NAME dialogs-textfit-dpr${_dpr}-font${_font} COMMAND tst_dialogs textFitMatrix)
        set_tests_properties(dialogs-textfit-dpr${_dpr}-font${_font} PROPERTIES TIMEOUT 240
            ENVIRONMENT "${_dialogs_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr};TEXTFIT_FONT_SCALE=${_font}")
    endforeach()
endforeach()

# Probe of the click-outside rule (tests/test_chooser_dismiss_xephyr.py, an XTEST driver in a private Xephyr; always built, the test skips without a display).
add_executable(chooser_dismiss_probe chooser_dismiss_probe.cpp)
target_include_directories(chooser_dismiss_probe PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(chooser_dismiss_probe PRIVATE pcmanfm-core)
add_test(NAME chooser-dismiss-xephyr COMMAND ${DBUS_RUN_SESSION} -- ${CMAKE_COMMAND} -E env
    "CHOOSER_PROBE=$<TARGET_FILE:chooser_dismiss_probe>"
    ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tests/test_chooser_dismiss_xephyr.py)
set_tests_properties(chooser-dismiss-xephyr PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77 ENVIRONMENT "LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")

# Optional: the framed dialogs on a PRIVATE nested Xephyr with a real window manager (`-DEXPLORER_X11_TESTS=ON`, `ctest -L x11`): metacity without a
# compositor (opaque + mask) and muffin with one (ARGB + the 24 px shadow margin); drag, Esc / X / Alt+F4 and, for the chooser, closing on focus loss.
if(EXPLORER_X11_TESTS)
    add_executable(dialogs_probe dialogs_probe.cpp)
    target_include_directories(dialogs_probe PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
    target_link_libraries(dialogs_probe PRIVATE pcmanfm-core)
    foreach(_wm none compositor)
        add_test(NAME dialogs-x11-${_wm} COMMAND ${PROJECT_SOURCE_DIR}/tests/run_dialogs_x11.sh $<TARGET_FILE:dialogs_probe> ${_wm} ${CMAKE_BINARY_DIR}/dialogs-x11-${_wm})
        set_tests_properties(dialogs-x11-${_wm} PROPERTIES LABELS "x11;optional" TIMEOUT 300 SKIP_RETURN_CODE 77 RUN_SERIAL TRUE
            ENVIRONMENT "LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
    endforeach()
endif()
