# SPDX-License-Identifier: GPL-2.0-or-later
# Lot L7 (phase 8): transient menus and popups (drop menu, tab menu, tooltips, suggestion popup of the address bar, many-files box).
# One binary, run per device pixel ratio and font scale (light/dark and pt-BR/en loop inside).
add_executable(tst_transient tst_transient.cpp)
target_compile_options(tst_transient PRIVATE -fexceptions)
target_include_directories(tst_transient PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/common)
target_compile_definitions(tst_transient PRIVATE APP_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
target_link_libraries(tst_transient PRIVATE pcmanfm-core Qt6::Test)
set(_transient_env "QT_QPA_PLATFORM=offscreen;QT_FONT_DPI=96;QT_LOGGING_RULES=qt.qpa.*=false;LC_ALL=C.UTF-8;LANG=C.UTF-8;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
foreach(_dpr IN ITEMS 1 1.5 2)
    string(REPLACE "." "" _tag "${_dpr}")
    add_test(NAME transient-dpr${_tag} COMMAND tst_transient)
    set_tests_properties(transient-dpr${_tag} PROPERTIES TIMEOUT 240
        ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=${_dpr};${_transient_env}")
endforeach()
# Larger fonts (accessibility): the menus, tips and the popup must still hold their text.
foreach(_font IN ITEMS 1.2 1.5)
    string(REPLACE "." "" _tag "${_font}")
    add_test(NAME transient-font${_tag} COMMAND tst_transient)
    set_tests_properties(transient-font${_tag} PROPERTIES TIMEOUT 240
        ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=1;TRANSIENT_FONT_SCALE=${_font};${_transient_env}")
endforeach()
if(EXPLORER_ICON_THEME STREQUAL "clean")
    add_test(NAME transient-clean COMMAND tst_transient)
    set_tests_properties(transient-clean PROPERTIES TIMEOUT 240 ENVIRONMENT "EXPLORER_ICON_SET=clean;QT_SCALE_FACTOR=1;${_transient_env}")
endif()
