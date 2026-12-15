# SPDX-License-Identifier: GPL-2.0-or-later
# "Open with" lists the applications whose .desktop file declares the type in a folder without a current mimeinfo.cache
# (ExplorerChooser::unindexedAppsForType, Launcher::guardFileMenu). Private HOME/XDG tree made by main(). No test hook: also built in Release.
add_executable(tst_openwith tst_openwith.cpp)
set_target_properties(tst_openwith PROPERTIES AUTOUIC OFF)
target_include_directories(tst_openwith PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_openwith PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME openwith COMMAND tst_openwith)
set_tests_properties(openwith PROPERTIES TIMEOUT 120 LABELS "openwith"
    ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_LOGGING_RULES=qt.qpa.*=false;QT_QPA_PLATFORM=offscreen;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
