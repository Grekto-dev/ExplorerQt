# SPDX-License-Identifier: GPL-2.0-or-later
# Undo / Redo of file operations (docs/fidelity/undo.md): rename, move, copy, new, move to the Lixeira, undone and redone on real files with
# libfm's real jobs; the owner's folder rule; refusal of a changed state; no overwrite; one history for every window; text fields keep Ctrl+Z.
# The Lixeira slots need the private session of the runner (own HOME/XDG_DATA_HOME/D-Bus) and skip otherwise.
add_executable(tst_undo tst_undo.cpp)
target_compile_options(tst_undo PRIVATE -fexceptions)
target_include_directories(tst_undo PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_undo PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME undo COMMAND tst_undo)
set_tests_properties(undo PROPERTIES TIMEOUT 300
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FONT_DPI=96;QT_SCALE_FACTOR=1;EXPLORER_ICON_SET=fluent;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
