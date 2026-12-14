# SPDX-License-Identifier: GPL-2.0-or-later
# "Show in folder" (docs/fidelity/show-items.md): org.freedesktop.FileManager1 and file arguments. Each run gets its OWN session bus
# (fake owners of the well-known name must never meet another test's bus). No test hook: also built in a Release configuration.
add_executable(tst_showitems tst_showitems.cpp)
target_compile_options(tst_showitems PRIVATE -fexceptions)
set_target_properties(tst_showitems PROPERTIES AUTOUIC OFF)
target_include_directories(tst_showitems PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_showitems PRIVATE pcmanfm-core Qt6::Test Qt6::DBus)
add_test(NAME showitems COMMAND ${DBUS_RUN_SESSION} -- $<TARGET_FILE:tst_showitems>)
set_tests_properties(showitems PROPERTIES TIMEOUT 180 LABELS "showitems"
    ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_LOGGING_RULES=qt.qpa.*=false;QT_QPA_PLATFORM=offscreen;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
