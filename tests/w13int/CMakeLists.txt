# SPDX-License-Identifier: GPL-2.0-or-later
# Integration of wave 13 (docs/fidelity/integration-w13.md): w13-del (delete / Recycle Bin boxes) and w13-ren (rename / chooser / net-error boxes) both
# sanitise file names. They now share ONE explorersafetext.{h,cpp}: the names both sides call give the same answer, nothing else defines the
# rule, and the rename box fed a link-over-folder case shows the sanitised name of the unified function (A1 + M4).
add_executable(tst_w13int tst_w13int.cpp)
target_compile_options(tst_w13int PRIVATE -fexceptions)
target_compile_definitions(tst_w13int PRIVATE W13INT_SOURCE_DIR="${PROJECT_SOURCE_DIR}/pcmanfm")
target_include_directories(tst_w13int PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/textfit)
target_link_libraries(tst_w13int PRIVATE pcmanfm-core Qt6::Test)
set(_w13int_env "EXPLORER_ICON_SET=fluent;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
foreach(_dpr IN ITEMS 1 2)
    add_test(NAME w13int-dpr-${_dpr} COMMAND tst_w13int)
    set_tests_properties(w13int-dpr-${_dpr} PROPERTIES TIMEOUT 240
        ENVIRONMENT "${_w13int_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr}")
endforeach()
