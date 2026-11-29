# SPDX-License-Identifier: GPL-2.0-or-later
# w26: ExplorerQt copies (never moves) the folders of the former name on the first run: pure function + the real Application with an old profile.
add_executable(tst_legacymigration tst_legacymigration.cpp)
target_compile_options(tst_legacymigration PRIVATE -fexceptions)
target_include_directories(tst_legacymigration PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_legacymigration PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME legacy-migration COMMAND ${DBUS_RUN_SESSION} -- $<TARGET_FILE:tst_legacymigration>)
set_tests_properties(legacy-migration PROPERTIES TIMEOUT 60
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
