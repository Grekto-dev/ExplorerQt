# SPDX-License-Identifier: GPL-2.0-or-later
# w19-trash: the application must open its windows while the VFS (gvfsd-trash stuck on a dead network mount) does not answer
# `trash:///` -- the trash:/// support is asked off the GUI thread (Settings), by the side pane's places model (libfm-qt patch 0004) and the
# saved tabs are checked with a bounded stat. The test simulates the stuck daemon by defining g_file_query_exists / g_file_query_info in
# the executable (it needs the symbols exported: libfm-qt6.so's calls bind to them).
add_executable(tst_startupblock tst_startupblock.cpp)
target_compile_options(tst_startupblock PRIVATE -fexceptions)
target_include_directories(tst_startupblock PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_startupblock PRIVATE pcmanfm-core Qt6::Test ${CMAKE_DL_LIBS})
set_target_properties(tst_startupblock PROPERTIES ENABLE_EXPORTS ON)
add_test(NAME startup-block COMMAND tst_startupblock)
set_tests_properties(startup-block PROPERTIES TIMEOUT 120
    ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
# The same test against a REAL stuck gvfsd-trash (hung FUSE in a user namespace, tests/startup/hung_fuse_ns.py); skipped (77) without user namespaces.
add_test(NAME startup-block-real-fuse COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/run_real_hung_fuse.sh $<TARGET_FILE:tst_startupblock> ${Python3_EXECUTABLE})
set_tests_properties(startup-block-real-fuse PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77
    ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
