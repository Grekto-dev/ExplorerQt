# SPDX-License-Identifier: GPL-2.0-or-later
# Preferences > "Reset everything…" (docs/fidelity/reset-defaults.md): the button, the question, the copy, every store of the profile, the open
# windows and a second process. Private HOME/XDG (made by main()).
#   RESET_SHOTS=<dir>  writes the window, the question and the notice (theTextsFit).
find_program(DBUS_RUN_SESSION dbus-run-session REQUIRED)
add_executable(tst_resetdefaults tst_resetdefaults.cpp)
target_compile_options(tst_resetdefaults PRIVATE -fexceptions)
set_target_properties(tst_resetdefaults PROPERTIES AUTOUIC OFF)
target_include_directories(tst_resetdefaults PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/textfit)
target_compile_definitions(tst_resetdefaults PRIVATE RESET_SOURCE_DIR="${PROJECT_SOURCE_DIR}" APP_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
target_link_libraries(tst_resetdefaults PRIVATE pcmanfm-core Qt6::Test)
set(_reset_env "EXPLORER_ICON_SET=fluent;QT_FONT_DPI=96;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
add_test(NAME reset-defaults COMMAND ${DBUS_RUN_SESSION} -- $<TARGET_FILE:tst_resetdefaults>)
set_tests_properties(reset-defaults PROPERTIES TIMEOUT 300
    ENVIRONMENT "${_reset_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr1.json;QT_SCALE_FACTOR=1")
foreach(_dpr IN ITEMS 1 1.5)
    add_test(NAME reset-defaults-textfit-dpr${_dpr}-font1.5 COMMAND tst_resetdefaults theTextsFit)
    set_tests_properties(reset-defaults-textfit-dpr${_dpr}-font1.5 PROPERTIES TIMEOUT 200
        ENVIRONMENT "${_reset_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_SCALE_FACTOR=${_dpr};TEXTFIT_FONT_SCALE=1.5")
endforeach()
