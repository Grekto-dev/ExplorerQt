# SPDX-License-Identifier: GPL-2.0-or-later
# Rounded corners of the main window (pixels of the four corners per DPR, shadow margin, maximized = square, opaque-mask fallback,
# switch back to square corners). _chrome_test_env comes from tests/CMakeLists.txt.
add_executable(tst_windowshape tst_windowshape.cpp)
target_compile_options(tst_windowshape PRIVATE -fexceptions)
target_include_directories(tst_windowshape PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_windowshape PRIVATE pcmanfm-core Qt6::Test)
foreach(_dpr IN ITEMS 1 1.5 2)
    add_test(NAME explorer-windowshape-dpr-${_dpr} COMMAND tst_windowshape)
    set_tests_properties(explorer-windowshape-dpr-${_dpr} PROPERTIES TIMEOUT 120
        ENVIRONMENT "EXPLORER_ICON_SET=fluent;${_chrome_test_env};QT_SCALE_FACTOR=${_dpr}")
endforeach()

# Optional: the same window on a PRIVATE nested Xephyr with a real window manager (`-DEXPLORER_X11_TESTS=ON`, `ctest -L x11`): metacity without
# a compositor (opaque window + mask) and muffin with one (ARGB + shadow margin + _GTK_FRAME_EXTENTS). Absent tools => skipped (77).
if(EXPLORER_X11_TESTS)
    foreach(_wm none compositor)
        add_test(NAME main-window-x11-${_wm} COMMAND ${PROJECT_SOURCE_DIR}/tests/run_main_window_x11.sh $<TARGET_FILE:win11-explorer-qt> ${_wm} ${CMAKE_BINARY_DIR}/main-window-x11-${_wm})
        set_tests_properties(main-window-x11-${_wm} PROPERTIES LABELS "x11;optional" TIMEOUT 300 SKIP_RETURN_CODE 77 RUN_SERIAL TRUE
            ENVIRONMENT "LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
    endforeach()
endif()
