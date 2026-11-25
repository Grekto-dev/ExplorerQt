# SPDX-License-Identifier: GPL-2.0-or-later
# Transfer dialog (phase 8, wave 5 item D): speed graph pixels per DPR, pt-BR formats, windows modes/themes, conflict and error pages.
# _private_fm_prefix comes from the top-level CMakeLists (the private libfm overlay).
add_executable(tst_transferdlg tst_transferdlg.cpp)
target_compile_options(tst_transferdlg PRIVATE -fexceptions)
target_include_directories(tst_transferdlg PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_transferdlg PRIVATE pcmanfm-core Qt6::Test)
set(_transferdlg_env "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
add_test(NAME explorer-transferdlg COMMAND tst_transferdlg)
set_tests_properties(explorer-transferdlg PROPERTIES TIMEOUT 120 ENVIRONMENT "${_transferdlg_env}")
# The graph is painted in device pixels: the same measured geometry/colours must hold at a fractional and a 2x ratio.
foreach(_dpr IN ITEMS 1.5 2)
    add_test(NAME explorer-transferdlg-dpr-${_dpr} COMMAND tst_transferdlg
        graphBordersRingAndSizeAtEveryDpr graphGeometryAndColoursDark graphGeometryAndColoursLight
        speedLineAndLabelFollowTheCurrentSpeedAndHideWhenPaused labelSitsAboveTheLineRightAlignedAndFlipsBelowAtTheTop
        curveStartsAtTheLeftEdgeAtTheFirstSampleValue noDataDrawsOnlyBackgroundAndGrid graphIsAccessibleWithNameAndCurrentSpeed)
    set_tests_properties(explorer-transferdlg-dpr-${_dpr} PROPERTIES TIMEOUT 120 ENVIRONMENT "${_transferdlg_env};QT_SCALE_FACTOR=${_dpr}")
endforeach()
