# SPDX-License-Identifier: GPL-2.0-or-later
# A screen reader reading lists and trees that were just reloaded (pcmanfm/explorera11yguard.h): the questions reach the program over a real
# D-Bus call to a virtual object, as those of the AT-SPI bridge do. Needs a session bus (the gate runs every test under its own); skipped
# without one. Uses the test hooks (EXPLORER_TEST_HOOKS): not built in a distributable (Release) configuration.
add_executable(tst_a11yguard tst_a11yguard.cpp)
target_compile_options(tst_a11yguard PRIVATE -fexceptions)
set_target_properties(tst_a11yguard PROPERTIES AUTOUIC OFF)
target_include_directories(tst_a11yguard PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_a11yguard PRIVATE pcmanfm-core Qt6::Test Qt6::GuiPrivate Qt6::DBus)
if(EXPLORER_TEST_HOOKS)
    add_test(NAME explorer-a11y COMMAND tst_a11yguard)
    set_tests_properties(explorer-a11y PROPERTIES TIMEOUT 300 ENVIRONMENT
        "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr1.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=1;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
else()
    set_target_properties(tst_a11yguard PROPERTIES EXCLUDE_FROM_ALL ON)
endif()
