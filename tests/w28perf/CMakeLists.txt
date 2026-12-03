# SPDX-License-Identifier: GPL-2.0-or-later
# Wave 28 (performance + debugging, docs/perf/): the corrections the sanitizer build asked for (sort column -1, event filters of a dying child
# view / dialog) and each optimisation with the proof that nothing was lost (empty-folder text without a timer, trimmed heap, cached dates, shadow
# image, Hayden validation cache, deferred settings writes).
add_executable(tst_w28perf tst_w28perf.cpp)
target_compile_options(tst_w28perf PRIVATE -fexceptions)
target_compile_definitions(tst_w28perf PRIVATE EXPLORER_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
set_target_properties(tst_w28perf PROPERTIES AUTOUIC OFF)
target_include_directories(tst_w28perf PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_w28perf PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME explorer-w28perf COMMAND tst_w28perf)
set_tests_properties(explorer-w28perf PROPERTIES TIMEOUT 300
    ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;QT_FONT_DPI=96;QT_SCALE_FACTOR=1;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
# the same test at DPR 1.5 and 2 (the uniform row height is measured in device pixels: the A4 trap shows differently per DPR)
foreach(_dpr IN ITEMS 1.5 2)
    add_test(NAME explorer-w28perf-dpr-${_dpr} COMMAND tst_w28perf)
    set_tests_properties(explorer-w28perf-dpr-${_dpr} PROPERTIES TIMEOUT 300
        ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr};LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
endforeach()
