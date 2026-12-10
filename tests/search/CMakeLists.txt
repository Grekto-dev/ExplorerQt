# SPDX-License-Identifier: GPL-2.0-or-later
# p12: recursive search by name and content (pcmanfm/explorersearch.*): widget-free, built on its own with QtCore (fast, isolated).
# Matching/normalisation, relevance, extractors (text, RTF, OOXML, OpenDocument, EPUB, PDF through pdftotext), limits/timeouts/cancel,
# links, other file systems, a FUSE server, the text cache and the tree snapshots.
add_executable(tst_searchengine tst_searchengine.cpp ${PROJECT_SOURCE_DIR}/pcmanfm/explorersearch.cpp ${PROJECT_SOURCE_DIR}/pcmanfm/explorerfoldersize.cpp)
target_compile_options(tst_searchengine PRIVATE -fexceptions -UQT_USE_QSTRINGBUILDER)
target_compile_definitions(tst_searchengine PRIVATE EXPLORER_TEST_HOOKS=1 FUSE_NS_PY="${PROJECT_SOURCE_DIR}/tests/live/fuse_ns.py")
target_include_directories(tst_searchengine PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm "${Qt6Core_PRIVATE_INCLUDE_DIRS}")
target_link_libraries(tst_searchengine PRIVATE Qt6::Core Qt6::Test)
add_test(NAME explorer-search-engine COMMAND tst_searchengine)
set_tests_properties(explorer-search-engine PROPERTIES TIMEOUT 300 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# The box of the real main window (pcmanfm-core): typing, streaming results, relevance order, column sort, Esc / chdir, empty message,
# GUI responsiveness, snapshot, idle refresh. Uses the test hooks of pcmanfm-core (EXPLORER_TEST_HOOKS): not built in a Release configuration.
if(EXPLORER_TEST_HOOKS)
    add_executable(tst_searchui tst_searchui.cpp)
    target_compile_options(tst_searchui PRIVATE -fexceptions)
    target_link_libraries(tst_searchui PRIVATE pcmanfm-core Qt6::Test)
    target_link_options(tst_searchui PRIVATE -rdynamic)   # names of the app's own functions in the benchmark's sampling profile (SEARCH_PROF)
    add_test(NAME explorer-search-ui COMMAND tst_searchui)
    set_tests_properties(explorer-search-ui PROPERTIES TIMEOUT 300 ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
endif()
