# SPDX-License-Identifier: GPL-2.0-or-later
# Wave 13 (w13-del): every delete / empty path goes through the app's own box (pcmanfm/explorerfileprompts.*): a file system with no Recycle Bin
# never reaches libfm's trash job, the context menus of the views and of the Recycle Bin ask with the app's box, nothing outside the prompts
# module calls libfm's trashFiles / deleteFiles, names and original locations are sanitised against bidi / control characters.
# Captures go to $DELPATHS_SHOTS when it is set.
add_executable(tst_delpaths tst_delpaths.cpp)
target_compile_options(tst_delpaths PRIVATE -fexceptions)
target_compile_definitions(tst_delpaths PRIVATE EXPLORER_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm" SOURCE_PCMANFM_DIR="${PROJECT_SOURCE_DIR}/pcmanfm")
target_include_directories(tst_delpaths PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_delpaths PRIVATE pcmanfm-core Qt6::Test)
set(_dp_env "EXPLORER_ICON_SET=fluent;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
foreach(_dpr IN ITEMS 1 2)
    add_test(NAME delpaths-dpr-${_dpr} COMMAND tst_delpaths)
    set_tests_properties(delpaths-dpr-${_dpr} PROPERTIES TIMEOUT 240
        ENVIRONMENT "${_dp_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr}")
endforeach()
