# SPDX-License-Identifier: GPL-2.0-or-later
# p11: the folder size of the item tip (pcmanfm/explorerfoldersize.*): widget-free, built on its own with only QtCore (fast, isolated).
# The walk (links, hard links, sparse files, unreadable folders, odd names, other file systems, a FUSE server, 200 000 files) and the
# service (one low-priority worker, cancel <= 50 ms, cache, nothing awake at rest).
add_executable(tst_foldersize tst_foldersize.cpp ${PROJECT_SOURCE_DIR}/pcmanfm/explorerfoldersize.cpp)
target_compile_options(tst_foldersize PRIVATE -fexceptions -UQT_USE_QSTRINGBUILDER)   # plain QByteArray + "x" in the fixtures
target_compile_definitions(tst_foldersize PRIVATE EXPLORER_TEST_HOOKS=1 FUSE_NS_PY="${PROJECT_SOURCE_DIR}/tests/live/fuse_ns.py")
target_include_directories(tst_foldersize PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_foldersize PRIVATE Qt6::Core Qt6::Test)
add_test(NAME explorer-foldersize COMMAND tst_foldersize)
set_tests_properties(explorer-foldersize PROPERTIES TIMEOUT 300 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# The item tip in the real main window (pcmanfm-core): hover -> "Tamanho" grows in place -> total; leaving cancels; the GUI stays responsive
# during 200 000 files; nothing awake at rest. DPR 1 only (real pointer).
# uses the test hooks of pcmanfm-core (EXPLORER_TEST_HOOKS): not built in a distributable (Release) configuration
if(EXPLORER_TEST_HOOKS)
    add_executable(tst_foldersizetip tst_foldersizetip.cpp)
    target_compile_options(tst_foldersizetip PRIVATE -fexceptions)
    target_compile_definitions(tst_foldersizetip PRIVATE EXPLORER_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
    target_link_libraries(tst_foldersizetip PRIVATE pcmanfm-core Qt6::Test)
    add_test(NAME explorer-foldersize-tip COMMAND tst_foldersizetip)
    set_tests_properties(explorer-foldersize-tip PROPERTIES TIMEOUT 300 ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
endif()
