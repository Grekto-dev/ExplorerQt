# SPDX-License-Identifier: GPL-2.0-or-later
# The first opening of every dropdown of the top bars equals the second and the content hint (docs/fidelity/dropdown-first-open.md).
add_executable(tst_dropdownfirst tst_dropdownfirst.cpp)
target_compile_options(tst_dropdownfirst PRIVATE -fexceptions)
target_include_directories(tst_dropdownfirst PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_dropdownfirst PRIVATE pcmanfm-core Qt6::Test)
set(_df_env "QT_LOGGING_RULES=qt.qpa.*=false;QT_FONT_DPI=96;EXPLORER_ICON_SET=fluent;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
add_test(NAME dropdown-first-dpr1 COMMAND tst_dropdownfirst)
set_tests_properties(dropdown-first-dpr1 PROPERTIES TIMEOUT 600 ENVIRONMENT "QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr1.json;QT_SCALE_FACTOR=1;${_df_env}")
foreach(_dpr 1.5 2)
    string(REPLACE "." "" _tag "${_dpr}")
    add_test(NAME dropdown-first-dpr${_tag} COMMAND tst_dropdownfirst)
    set_tests_properties(dropdown-first-dpr${_tag} PROPERTIES TIMEOUT 600 ENVIRONMENT "QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_SCALE_FACTOR=${_dpr};${_df_env}")
endforeach()
