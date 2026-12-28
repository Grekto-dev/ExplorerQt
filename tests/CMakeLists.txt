# SPDX-License-Identifier: GPL-2.0-or-later
find_package(Qt6Test ${QT_MINIMUM_VERSION} REQUIRED)
find_package(Python3 COMPONENTS Interpreter REQUIRED)
find_package(X11 REQUIRED)
add_executable(tst_explorer tst_explorer.cpp)
# Exercise scope cleanup during exception unwinding in this test executable.
target_compile_options(tst_explorer PRIVATE -fexceptions)
target_include_directories(tst_explorer PRIVATE ${X11_INCLUDE_DIR})
target_link_libraries(tst_explorer PRIVATE pcmanfm-core Qt6::Test ${X11_LIBRARIES})
add_test(NAME explorer-ui COMMAND tst_explorer)
# These suites measure pixels/theme names of the Fluent glyphs (folder colour, "Fluent dark theme installed", legibility thresholds
# tuned on Fluent art), so they pin the Fluent set through the environment (EXPLORER_ICON_SET=fluent wins over Appearance/IconTheme).
set_tests_properties(explorer-ui PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 90)
# Phase 5 / content front: pixel checks of the file list against the measured Windows 11 light reference.
add_executable(tst_content content/tst_content.cpp)
target_compile_options(tst_content PRIVATE -fexceptions)
target_compile_definitions(tst_content PRIVATE EXPLORER_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
target_link_libraries(tst_content PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME explorer-content COMMAND tst_content)
set_tests_properties(explorer-content PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 120)
# Wave 7 (hover): the item plate / infotip of every view mode and state, light and dark, at DPR 1, 1.5 and 2 .
add_executable(tst_hover content/tst_hover.cpp)
target_compile_options(tst_hover PRIVATE -fexceptions)
target_compile_definitions(tst_hover PRIVATE EXPLORER_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
target_link_libraries(tst_hover PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME explorer-hover COMMAND tst_hover)
set_tests_properties(explorer-hover PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 150)
foreach(_dpr IN ITEMS 1.5 2)
    add_test(NAME explorer-hover-fluent-dpr-${_dpr} COMMAND tst_hover)
    set_tests_properties(explorer-hover-fluent-dpr-${_dpr} PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=${_dpr};QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 200)
endforeach()
# Wave 21: "Icones grandes" draws the icons 10 % bigger, thumbnails and every other mode unchanged (DPR 1 / 1.5 / 2).
# p12 (hit area, found in 0.3.2): the icon-mode item is its plate for hover, clicks, menus, tips and the rubber band.
add_executable(tst_hitplate content/tst_hitplate.cpp)
target_compile_options(tst_hitplate PRIVATE -fexceptions)
target_link_libraries(tst_hitplate PRIVATE pcmanfm-core Qt6::Test)
foreach(_dpr 1 1.5 2)
    add_test(NAME explorer-hitplate-dpr-${_dpr} COMMAND tst_hitplate)
    set_tests_properties(explorer-hitplate-dpr-${_dpr} PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=${_dpr};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 300)
endforeach()
# p12 (owner's recording): the icon-mode rename editor grows over the rows below to show the whole name; slow click renames.
add_executable(tst_renameeditor content/tst_renameeditor.cpp)
target_compile_options(tst_renameeditor PRIVATE -fexceptions)
target_link_libraries(tst_renameeditor PRIVATE pcmanfm-core Qt6::Test)
foreach(_dpr 1 1.5 2)
    add_test(NAME explorer-rename-editor-dpr-${_dpr} COMMAND tst_renameeditor)
    set_tests_properties(explorer-rename-editor-dpr-${_dpr} PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=${_dpr};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 400)
endforeach()

add_executable(tst_largeicons content/tst_largeicons.cpp)
target_compile_options(tst_largeicons PRIVATE -fexceptions)
target_compile_definitions(tst_largeicons PRIVATE EXPLORER_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
target_link_libraries(tst_largeicons PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME explorer-large-icons COMMAND tst_largeicons)
set_tests_properties(explorer-large-icons PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 200)
foreach(_dpr IN ITEMS 1.5 2)
    add_test(NAME explorer-large-icons-dpr-${_dpr} COMMAND tst_largeicons)
    set_tests_properties(explorer-large-icons-dpr-${_dpr} PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=${_dpr};QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 200)
endforeach()
# The mark of a symbolic link in the bottom left quadrant of the icon, in every view mode (main window and dialog list), both icon themes.
if(EXPLORER_TEST_HOOKS)   # the synthetic Windows set needs the hooks
    add_executable(tst_linkbadge content/tst_linkbadge.cpp)
    target_compile_options(tst_linkbadge PRIVATE -fexceptions)
    target_include_directories(tst_linkbadge PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/common)
    target_link_libraries(tst_linkbadge PRIVATE pcmanfm-core Qt6::Test Qt6::Network)
    foreach(_dpr IN ITEMS 1 1.5 2)
        add_test(NAME link-badge-dpr-${_dpr} COMMAND tst_linkbadge)
        set_tests_properties(link-badge-dpr-${_dpr} PROPERTIES ENVIRONMENT "QT_SCALE_FACTOR=${_dpr};QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 500)
    endforeach()
endif()
# Wave 22: the view mode / sort of each folder persists (per folder, default = last choice, atomic file written at once).
add_executable(tst_viewpersist content/tst_viewpersist.cpp)
target_compile_options(tst_viewpersist PRIVATE -fexceptions)
target_link_libraries(tst_viewpersist PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME explorer-view-persist COMMAND tst_viewpersist)
set_tests_properties(explorer-view-persist PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 200)
# p19: the default view and sort of folders is a choice of Preferences; a change inside a folder is about that folder (docs/fidelity/folder-view-default.md).
add_executable(tst_viewdefault content/tst_viewdefault.cpp)
target_compile_options(tst_viewdefault PRIVATE -fexceptions)
target_link_libraries(tst_viewdefault PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME explorer-view-default COMMAND tst_viewdefault)
set_tests_properties(explorer-view-default PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 300)
# p21: the mouse wheel without Ctrl (docs/fidelity/wheel-scroll.md).
add_executable(tst_wheelscroll content/tst_wheelscroll.cpp)
target_compile_options(tst_wheelscroll PRIVATE -fexceptions)
set_target_properties(tst_wheelscroll PROPERTIES AUTOUIC OFF)
target_compile_definitions(tst_wheelscroll PRIVATE WHEEL_SCROLL_JSON="${CMAKE_CURRENT_SOURCE_DIR}/content/wheel-scroll.json")
target_link_libraries(tst_wheelscroll PRIVATE pcmanfm-core Qt6::Test Qt6::GuiPrivate)
add_test(NAME explorer-wheel-scroll COMMAND tst_wheelscroll)
set_tests_properties(explorer-wheel-scroll PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 600)
# p20: Ctrl + mouse wheel changes the size of the icons and the view mode (docs/fidelity/ctrl-wheel-zoom.md).
add_executable(tst_ctrlwheel content/tst_ctrlwheel.cpp)
target_compile_options(tst_ctrlwheel PRIVATE -fexceptions)
target_compile_definitions(tst_ctrlwheel PRIVATE CTRL_WHEEL_JSON="${CMAKE_CURRENT_SOURCE_DIR}/content/ctrl-wheel-zoom.json")
target_link_libraries(tst_ctrlwheel PRIVATE pcmanfm-core Qt6::Test ${CMAKE_DL_LIBS})
target_link_options(tst_ctrlwheel PRIVATE -rdynamic)   # the test counts the layouts of the lists: libfm finds the function of the test
add_test(NAME explorer-ctrl-wheel COMMAND tst_ctrlwheel)
set_tests_properties(explorer-ctrl-wheel PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 600)
# p21: the title of the column under the pointer lights up, with a real pointer and the pixels of the window (docs/fidelity/hover-states.md, "Column titles").
add_executable(tst_headerhover content/tst_headerhover.cpp)
target_compile_options(tst_headerhover PRIVATE -fexceptions)
target_compile_definitions(tst_headerhover PRIVATE HEADER_HOVER_JSON="${CMAKE_CURRENT_SOURCE_DIR}/content/header-hover.json")
target_include_directories(tst_headerhover PRIVATE "${Qt6Gui_PRIVATE_INCLUDE_DIRS}")   # the pixels of the window (qpa/qplatformbackingstore.h)
target_link_libraries(tst_headerhover PRIVATE pcmanfm-core Qt6::Test)
foreach(_dpr 1 1.5 2)
    add_test(NAME explorer-header-hover-dpr-${_dpr} COMMAND tst_headerhover)
    set_tests_properties(explorer-header-hover-dpr-${_dpr} PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=${_dpr};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 200)
endforeach()
# p21: the filter of the column titles, with a real pointer; nothing hidden is selected or reached by an action (docs/fidelity/column-filter.md).
add_executable(tst_columnfilter content/tst_columnfilter.cpp)
target_compile_options(tst_columnfilter PRIVATE -fexceptions)
target_include_directories(tst_columnfilter PRIVATE "${Qt6Gui_PRIVATE_INCLUDE_DIRS}")   # the pixels of the window (qpa/qplatformbackingstore.h)
target_link_libraries(tst_columnfilter PRIVATE pcmanfm-core Qt6::Test)
target_compile_definitions(tst_columnfilter PRIVATE APP_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
foreach(_dpr 1 1.5 2)
    add_test(NAME explorer-column-filter-dpr-${_dpr} COMMAND tst_columnfilter)
    set_tests_properties(explorer-column-filter-dpr-${_dpr} PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=${_dpr};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 300)
endforeach()
# The list of a column filter on a second monitor (explorerpopupwindow.h): two offscreen screens side by side, as on the owner's desk.
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/offscreen-two-screens.json
    "{\"screens\":[{\"name\":\"first\",\"x\":0,\"y\":0,\"width\":1280,\"height\":1024,\"logicalDpi\":96,\"logicalBaseDpi\":96,\"dpr\":1},{\"name\":\"second\",\"x\":1280,\"y\":0,\"width\":1280,\"height\":1024,\"logicalDpi\":96,\"logicalBaseDpi\":96,\"dpr\":1}]}")
add_test(NAME explorer-column-filter-second-monitor COMMAND tst_columnfilter onTheSecondMonitor)
set_tests_properties(explorer-column-filter-second-monitor PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_CURRENT_BINARY_DIR}/offscreen-two-screens.json;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 120)
# Debugging 4: deleting the open folder from outside does not close the window; the tab goes to the nearest existing ancestor (docs/fidelity/folder-removed.md).
add_executable(tst_folderremoved content/tst_folderremoved.cpp)
target_compile_options(tst_folderremoved PRIVATE -fexceptions)
target_link_libraries(tst_folderremoved PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME explorer-folder-removed COMMAND tst_folderremoved)
set_tests_properties(explorer-folder-removed PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 200)
# Debugging 6 (QA2 F1): Sort > Type orders by the column TEXT (explorerTypeText), ties broken by name; cost <= 2x that of ordering by MIME.
add_executable(tst_sorttype content/tst_sorttype.cpp)
target_compile_options(tst_sorttype PRIVATE -fexceptions)
target_link_libraries(tst_sorttype PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME explorer-sort-type COMMAND tst_sorttype)
set_tests_properties(explorer-sort-type PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 300)
# Debugging 6 (QA2 V1) + w45: the Sort menu marks the active column and the active direction with the Windows dot (light/dark, LTR/RTL, DPR 1/1.5/2; at high DPR the screen is large: the menu does not wrap into two columns).
add_executable(tst_sortmenu content/tst_sortmenu.cpp)
target_compile_options(tst_sortmenu PRIVATE -fexceptions)
target_link_libraries(tst_sortmenu PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME explorer-sort-menu COMMAND tst_sortmenu)
set_tests_properties(explorer-sort-menu PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 200)
foreach(_dpr IN ITEMS 1.5 2)
    add_test(NAME explorer-sort-menu-dpr-${_dpr} COMMAND tst_sortmenu)
    set_tests_properties(explorer-sort-menu-dpr-${_dpr} PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=${_dpr};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 200)
endforeach()
# Debugging 6 (QA2 F2): "Open in Terminal" with the configured terminal missing uses another installed one (fallback list) or warns; controlled PATH, fake programs.
add_executable(tst_terminal content/tst_terminal.cpp)
target_compile_options(tst_terminal PRIVATE -fexceptions)
target_link_libraries(tst_terminal PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME explorer-terminal COMMAND tst_terminal)
set_tests_properties(explorer-terminal PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 200)
# w43-live: what the UI shows when ANOTHER process changes the folder (matrix surface x change, latency in ms; docs/fidelity/live-updates.md).
# run-live.sh makes the private HOME/XDG tree and the D-Bus session first (gvfsd-trash serves the test's own Recycle Bin).
find_program(LIVE_DBUS_RUN_SESSION dbus-run-session)
find_program(LIVE_BASH bash)
add_executable(tst_liveupdates live/tst_liveupdates.cpp)
target_compile_options(tst_liveupdates PRIVATE -fexceptions)
target_include_directories(tst_liveupdates PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_liveupdates PRIVATE pcmanfm-core Qt6::Test)
# the system refuses new inotify instances (the per-user limit): an LD_PRELOAD shim whose inotify_init* fail (compiled as C by the C++ driver)
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/libnoinotify.so
    COMMAND ${CMAKE_CXX_COMPILER} -shared -fPIC -x c -o ${CMAKE_CURRENT_BINARY_DIR}/libnoinotify.so ${PROJECT_SOURCE_DIR}/tests/live/noinotify.c
    DEPENDS ${PROJECT_SOURCE_DIR}/tests/live/noinotify.c VERBATIM)
add_custom_target(live_noinotify DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/libnoinotify.so)
add_dependencies(tst_liveupdates live_noinotify)
if(LIVE_DBUS_RUN_SESSION AND LIVE_BASH)
    set(_live_env "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
    add_test(NAME live-updates COMMAND ${LIVE_BASH} ${PROJECT_SOURCE_DIR}/tests/live/run-live.sh $<TARGET_FILE:tst_liveupdates>)
    set_tests_properties(live-updates PROPERTIES ENVIRONMENT "${_live_env}" TIMEOUT 600)
    add_test(NAME live-updates-noinotify COMMAND ${LIVE_BASH} ${PROJECT_SOURCE_DIR}/tests/live/run-live.sh $<TARGET_FILE:tst_liveupdates> inotifyRefused)
    set_tests_properties(live-updates-noinotify PROPERTIES ENVIRONMENT "${_live_env};LIVE_NOINOTIFY=1;LD_PRELOAD=${CMAKE_CURRENT_BINARY_DIR}/libnoinotify.so" TIMEOUT 300)
    add_test(NAME live-updates-nowatches COMMAND ${LIVE_BASH} ${PROJECT_SOURCE_DIR}/tests/live/run-live.sh $<TARGET_FILE:tst_liveupdates> inotifyRefused)
    set_tests_properties(live-updates-nowatches PROPERTIES ENVIRONMENT "${_live_env};LIVE_NOINOTIFY=1;NOINOTIFY_WATCHES=1;LD_PRELOAD=${CMAKE_CURRENT_BINARY_DIR}/libnoinotify.so" TIMEOUT 300)
    add_test(NAME live-updates-fuse COMMAND ${LIVE_BASH} ${PROJECT_SOURCE_DIR}/tests/live/run-live-fuse.sh $<TARGET_FILE:tst_liveupdates> fuseMount)
    set_tests_properties(live-updates-fuse PROPERTIES ENVIRONMENT "${_live_env}" TIMEOUT 300 SKIP_RETURN_CODE 77)
endif()
# Wave 26: the width of the navigation pane and the columns of the details view persist (per folder + default, debounced atomic store).
add_executable(tst_widthspersist content/tst_widthspersist.cpp)
target_compile_options(tst_widthspersist PRIVATE -fexceptions)
target_link_libraries(tst_widthspersist PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME explorer-widths-persist COMMAND tst_widthspersist)
set_tests_properties(explorer-widths-persist PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 300)
foreach(_dpr IN ITEMS 1.5 2)   # the width is stored in LOGICAL px: the same slots at a scaled screen
    add_test(NAME explorer-widths-persist-dpr-${_dpr} COMMAND tst_widthspersist)
    set_tests_properties(explorer-widths-persist-dpr-${_dpr} PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=${_dpr};QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 300)
endforeach()
# Wave 22: Preferences > Tema (system|light|dark), applied live to every window and persisted.
add_executable(tst_themepref content/tst_themepref.cpp)
target_compile_options(tst_themepref PRIVATE -fexceptions)
target_compile_definitions(tst_themepref PRIVATE EXPLORER_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
target_link_libraries(tst_themepref PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME explorer-theme-pref COMMAND tst_themepref)
set_tests_properties(explorer-theme-pref PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 200)
add_executable(tst_nav nav/tst_nav.cpp)
target_compile_options(tst_nav PRIVATE -fexceptions)
target_include_directories(tst_nav PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_nav PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME nav-ui COMMAND tst_nav)
# w33: the Recycle Bin row follows trash:/// live (empty / full glyph) in the three icon layers. The wrapper makes the private HOME/XDG tree and the
# D-Bus session (gvfsd-trash serves the test's own bin); the Windows-theme rows need the synthetic icon hooks.
if(EXPLORER_TEST_HOOKS)
    find_program(TRASHLIVE_DBUS_RUN_SESSION dbus-run-session)
    find_program(TRASHLIVE_BASH bash REQUIRED)
    if(TRASHLIVE_DBUS_RUN_SESSION)
        add_executable(tst_trashlive nav/tst_trashlive.cpp)
        target_compile_options(tst_trashlive PRIVATE -fexceptions)
        target_include_directories(tst_trashlive PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/common)
        target_link_libraries(tst_trashlive PRIVATE pcmanfm-core Qt6::Test Qt6::Network)
        add_test(NAME nav-trash-live COMMAND ${TRASHLIVE_BASH} ${PROJECT_SOURCE_DIR}/tests/nav/run-trashlive.sh $<TARGET_FILE:tst_trashlive>)
        set_tests_properties(nav-trash-live PROPERTIES TIMEOUT 300
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
        add_test(NAME explorer-ctrl-wheel-trash COMMAND ${TRASHLIVE_BASH} ${PROJECT_SOURCE_DIR}/tests/nav/run-trashlive.sh $<TARGET_FILE:tst_ctrlwheel> theRecycleBin deleteTakesWhatWasSelected)
        set_tests_properties(explorer-ctrl-wheel-trash PROPERTIES TIMEOUT 120
            ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
        add_test(NAME explorer-header-hover-trash COMMAND ${TRASHLIVE_BASH} ${PROJECT_SOURCE_DIR}/tests/nav/run-trashlive.sh $<TARGET_FILE:tst_headerhover> theRecycleBin)
        set_tests_properties(explorer-header-hover-trash PROPERTIES TIMEOUT 120
            ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
        add_test(NAME explorer-column-filter-trash COMMAND ${TRASHLIVE_BASH} ${PROJECT_SOURCE_DIR}/tests/nav/run-trashlive.sh $<TARGET_FILE:tst_columnfilter> theRecycleBin)
        set_tests_properties(explorer-column-filter-trash PROPERTIES TIMEOUT 120
            ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
        # w45: the Recycle Bin's own columns (Original Location, Date Deleted), same private-bin wrapper
        add_executable(tst_trashcols nav/tst_trashcols.cpp)
        target_compile_options(tst_trashcols PRIVATE -fexceptions)
        target_include_directories(tst_trashcols PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/common)
        target_link_libraries(tst_trashcols PRIVATE pcmanfm-core Qt6::Test)
        add_test(NAME nav-trash-columns COMMAND ${TRASHLIVE_BASH} ${PROJECT_SOURCE_DIR}/tests/nav/run-trashlive.sh $<TARGET_FILE:tst_trashcols>)
        set_tests_properties(nav-trash-columns PROPERTIES TIMEOUT 400
            ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
    endif()
endif()
# w46: the empty room beside the last header section is the colour of the sections (light/dark, LTR/RTL, with/without scroll bar) at DPR 1.5 / 2 (DPR 1: explorer-content).
foreach(_dpr IN ITEMS 1.5 2)
    add_test(NAME explorer-header-empty-area-dpr-${_dpr} COMMAND tst_content headerEmptyAreaIsTheSectionColour)
    set_tests_properties(explorer-header-empty-area-dpr-${_dpr} PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=${_dpr};QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 150)
endforeach()
set_tests_properties(nav-ui PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 120)
# Wave 6 (lists): Details column order/widths after navigation and the colour of a selected folder icon, with the Fluent set at 1.5x / 2x
# (DPR 1 is covered by explorer-content).
foreach(_dpr IN ITEMS 1.5 2)
    add_test(NAME explorer-content-lists-fluent-dpr-${_dpr} COMMAND tst_content detailsColumnsSurviveNavigation detailsUserWidthsPersistAcrossNavigationAndTabs selectedFolderIconKeepsItsColour)
    set_tests_properties(explorer-content-lists-fluent-dpr-${_dpr} PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=${_dpr};QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 150)
endforeach()
add_test(NAME isolation-contract COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_isolation.py)
add_test(NAME packaging-contract COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_packaging.py)
add_test(NAME user-packaging-contract COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_user_packaging.py)
# the copy of the application icon compiled into the program is what tools/icons/derive_app_icon_qt.py writes from the packaged file
add_test(NAME app-icon-derived COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/icons/derive_app_icon_qt.py --check)
set_tests_properties(user-packaging-contract PROPERTIES ENVIRONMENT "EXPLORER_BINARY=$<TARGET_FILE:explorerqt>;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
find_program(DBUS_RUN_SESSION dbus-run-session REQUIRED)
add_test(NAME cli-boundary COMMAND ${DBUS_RUN_SESSION} -- ${CMAKE_COMMAND} -E env
    "EXPLORER_BINARY=$<TARGET_FILE:explorerqt>"
    ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_cli.py)
set_tests_properties(cli-boundary PROPERTIES TIMEOUT 60 ENVIRONMENT "LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")

# FD-5: the CLI dialog is a REAL window: opened in a private Xephyr (nested in the host display), driven by XTEST keys, exits 0 with the path / 1 on Esc.
# Skips itself (77) without a host display (the nested Xephyr needs one) or without Xephyr / metacity / python-xlib.
add_test(NAME fd-cli-xephyr COMMAND ${DBUS_RUN_SESSION} -- ${CMAKE_COMMAND} -E env
    "EXPLORER_BINARY=$<TARGET_FILE:explorerqt>"
    ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_fd_xephyr.py)
set_tests_properties(fd-cli-xephyr PROPERTIES TIMEOUT 180 SKIP_RETURN_CODE 77 ENVIRONMENT "LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")

# The dialog of `--file-dialog --parent-xid N` (the portal's x11 parent) is listed on the taskbar under the CALLER's button: a fake Firefox window in a
# private Xephyr, the real dialog, its X properties read back (docs/fidelity/file-dialog-taskbar.md). Skips (77) like fd-cli-xephyr.
add_test(NAME fd-taskbar-group-xephyr COMMAND ${DBUS_RUN_SESSION} -- ${CMAKE_COMMAND} -E env
    "EXPLORER_BINARY=$<TARGET_FILE:explorerqt>"
    ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_fd_taskbar_group.py)
set_tests_properties(fd-taskbar-group-xephyr PROPERTIES TIMEOUT 180 SKIP_RETURN_CODE 77 ENVIRONMENT "LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")

# W31-persist: the dialog of `explorerqt --file-dialog --remember-key K` as a real process, twice in a row (needs the test hooks: EXPLORERQT_FD_TEST_DRAGS)
if(EXPLORER_TEST_HOOKS)
    add_test(NAME fd-cli-remember COMMAND ${DBUS_RUN_SESSION} -- ${CMAKE_COMMAND} -E env
        "EXPLORER_BINARY=$<TARGET_FILE:explorerqt>"
        "FD_REMEMBER_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr1.json"
        ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_fd_remember.py)
    set_tests_properties(fd-cli-remember PROPERTIES TIMEOUT 600 ENVIRONMENT "LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH};EXPLORER_ICON_SET=fluent")
endif()

add_executable(tst_about tst_about.cpp)
target_include_directories(tst_about PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_compile_definitions(tst_about PRIVATE EXPLORER_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm"
    EXPECTED_FORK_VERSION="${EXPLORERQT_VERSION}"
    EXPLORER_APP_ICON_SVG="${PROJECT_SOURCE_DIR}/packaging/icons/qt/explorerqt.svg"     # the icon QtSvg draws (derived from the packaged one): the reference of the app-icon slots
    EXPLORER_APP_ICON_PACKAGED_SVG="${PROJECT_SOURCE_DIR}/packaging/icons/explorerqt.svg")   # the owner's file (negative control: QtSvg skips its clip path)
target_link_libraries(tst_about PRIVATE pcmanfm-core Qt6::Test Qt6::Svg)
add_test(NAME explorer-about COMMAND ${DBUS_RUN_SESSION} -- $<TARGET_FILE:tst_about>)
set_tests_properties(explorer-about PROPERTIES TIMEOUT 120 ENVIRONMENT "LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
# The same page at 1.5x and 2x (offscreen: the device screen is 800x600, so the mouse slot stays in the 1x entry).
foreach(_dpr IN ITEMS 1.5 2)
    add_test(NAME explorer-about-dpr-${_dpr} COMMAND ${DBUS_RUN_SESSION} -- $<TARGET_FILE:tst_about>
        headerHasNameVersionAndDescription hasThePagesAboutOriginAndLicences originStatesTheMeasuredNumbers licencesAreExactlyTheOnesOfTheFiles
        readableInBothSchemesAndFollowsTheSchemeLive nothingIsClippedAtThisScale englishComesFromTheTranslationFile runtimeIdentities
        theAppIconIsThePackagedArtwork theWindowsOfTheAppCarryTheAppIconNotAFolder theAboutPageShowsTheAppIcon)
    set_tests_properties(explorer-about-dpr-${_dpr} PROPERTIES TIMEOUT 120
        ENVIRONMENT "QT_SCALE_FACTOR=${_dpr};LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
endforeach()
add_test(NAME naming-contract COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_naming.py)
add_test(NAME no-other-fm-names COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_naming.py Naming.test_no_other_file_manager_is_named)
add_test(NAME origin-stats-contract COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_origin_stats.py)
set_tests_properties(origin-stats-contract PROPERTIES TIMEOUT 120)
add_test(NAME portal-elevation-contract COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_portal_elevation.py)
add_test(NAME license-headers COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_licenses.py)
add_test(NAME public-docs COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_public_docs.py)
add_subdirectory(options)
add_subdirectory(dnd)
add_subdirectory(ctxmenu)
add_subdirectory(newmenu)
add_subdirectory(ctxmenucfg)
add_subdirectory(foldersize)
add_subdirectory(search)
add_subdirectory(bars)
add_subdirectory(statusinfo)
add_subdirectory(navmenu)
add_subdirectory(computer)
add_subdirectory(home)
add_subdirectory(commandbar)
add_subdirectory(dropdownfirst)
add_subdirectory(popupanim)
add_subdirectory(imageactions)

# Separate executable owns its icon qrc; production core keeps its single qrc.
add_subdirectory(icons)
# uses the application-icon test hooks (EXPLORER_TEST_HOOKS): not built in a distributable (Release) configuration
if(EXPLORER_TEST_HOOKS)
    add_subdirectory(appicons)
endif()
add_test(NAME fidelity-harness COMMAND ${Python3_EXECUTABLE} -m unittest discover -s ${PROJECT_SOURCE_DIR}/tests/fidelity -v)
add_test(NAME reference-capture-unit COMMAND ${Python3_EXECUTABLE} -m unittest discover -s ${PROJECT_SOURCE_DIR}/scripts/fidelity/reference -p test_capture.py -v)
add_test(NAME reference-capture-ids-unit COMMAND ${Python3_EXECUTABLE} -m unittest discover -s ${PROJECT_SOURCE_DIR}/scripts/fidelity/reference -p test_capture_ids.py -v)
add_test(NAME reference-timeline-unit COMMAND ${Python3_EXECUTABLE} -m unittest discover -s ${PROJECT_SOURCE_DIR}/scripts/fidelity/reference -p test_timeline.py -v)
set_tests_properties(reference-capture-ids-unit reference-timeline-unit PROPERTIES TIMEOUT 60)
add_test(NAME selection-wrapper-safety COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tests/test_selection_wrapper.py)
set_tests_properties(selection-wrapper-safety PROPERTIES ENVIRONMENT "EXPLORER_TEST_BINARY=$<TARGET_FILE:tst_explorer>;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
add_test(NAME selection-baseline COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tests/selection/probe_baseline.py)
set_tests_properties(fidelity-harness reference-capture-unit selection-baseline PROPERTIES TIMEOUT 60)

option(ENABLE_HEAVY_TRANSFER_TESTS "Build/register the real transfer integration tests (requires substantial free disk)" OFF)
if(ENABLE_HEAVY_TRANSFER_TESTS)
    set(LIBFMQT_SOURCE_DIR "${PROJECT_SOURCE_DIR}/.state/overlay-source/libfm-qt/src" CACHE PATH "Matching patched libfm-qt overlay source headers")
    set(LIBFMQT_INCLUDE_DIR "${PROJECT_SOURCE_DIR}/.state/libfm-overlay-prefix/include/libfm-qt6" CACHE PATH "Matching private overlay installed headers")
    if(NOT EXISTS "${LIBFMQT_SOURCE_DIR}/core/filetransferjob.h" OR NOT EXISTS "${LIBFMQT_INCLUDE_DIR}/fm-qt6_export.h")
        message(FATAL_ERROR "Heavy transfer tests require a built private overlay; run scripts/fidelity/build-libfm-overlay.sh")
    endif()
    # The dialog now depends on the window chrome, the speed graph and the conflict pages (explorerdialogchrome / explorerwindowshape /
    # explorerspeedgraph / explorerconflictdialog / explorertransferformat): the production core provides them, so the controller and the
    # dialog are no longer compiled a second time here (that would also duplicate their moc objects).
    add_executable(tst_explorertransfercontroller
        ${PROJECT_SOURCE_DIR}/tests/transfer/tst_explorertransfercontroller.cpp)
    target_include_directories(tst_explorertransfercontroller PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${LIBFMQT_SOURCE_DIR} ${LIBFMQT_INCLUDE_DIR})
    target_link_libraries(tst_explorertransfercontroller PRIVATE pcmanfm-core Qt6::Core Qt6::Test Qt6::Widgets fm-qt6)
    add_test(NAME transfer-controller-heavy COMMAND tst_explorertransfercontroller)
    set_tests_properties(transfer-controller-heavy PROPERTIES TIMEOUT 360 LABELS "heavy;transfer" RUN_SERIAL TRUE
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")

    # Data-loss / file-operation regressions (FO-01..FO-07) against the private overlay. Runs under a
    # private D-Bus session because restoring from trash:/// needs gvfsd-trash (HOME/XDG_* are redirected
    # to a temporary directory by the test itself before GIO caches them).
    find_program(DBUS_RUN_SESSION dbus-run-session)
    if(NOT DBUS_RUN_SESSION)
        message(FATAL_ERROR "fileops-safety needs dbus-run-session")
    endif()
    add_executable(tst_fileops_safety
        ${PROJECT_SOURCE_DIR}/tests/transfer/tst_fileops_safety.cpp)
    target_include_directories(tst_fileops_safety PRIVATE ${LIBFMQT_SOURCE_DIR} ${LIBFMQT_INCLUDE_DIR})
    target_link_libraries(tst_fileops_safety PRIVATE Qt6::Core Qt6::Test Qt6::Widgets fm-qt6)
    # The wrapper creates the private HOME/XDG tree BEFORE the bus (and gvfsd-trash) starts.
    find_program(FILEOPS_BASH bash REQUIRED)
    set_target_properties(tst_fileops_safety PROPERTIES ENABLE_EXPORTS ON)  # fault-injection interposers
    add_test(NAME fileops-safety COMMAND ${FILEOPS_BASH} ${PROJECT_SOURCE_DIR}/tests/transfer/run-fileops-safety.sh
        $<TARGET_FILE:tst_fileops_safety>)
    set_tests_properties(fileops-safety PROPERTIES TIMEOUT 180 LABELS "transfer;fileops"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")

    # Wrapper (signal cleanup) and guard (forged HOME/bus refused) of the test above; no GUI, no real trash.
    add_test(NAME fileops-safety-wrapper COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tests/transfer/test_fileops_safety_wrapper.py)
    set_tests_properties(fileops-safety-wrapper PROPERTIES TIMEOUT 120 LABELS "transfer;fileops"
        ENVIRONMENT "FILEOPS_TEST_BINARY=$<TARGET_FILE:tst_fileops_safety>;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")

    # Deterministic Job cancellation lifetime regression. The executable
    # interposes pthread_cond_broadcast, so its symbols must be exported.
    find_package(Threads REQUIRED)
    add_executable(tst_job_cancel_lifetime
        ${PROJECT_SOURCE_DIR}/tests/transfer/tst_job_cancel_lifetime.cpp)
    set_target_properties(tst_job_cancel_lifetime PROPERTIES ENABLE_EXPORTS ON)
    target_include_directories(tst_job_cancel_lifetime PRIVATE ${LIBFMQT_SOURCE_DIR} ${LIBFMQT_INCLUDE_DIR})
    target_link_libraries(tst_job_cancel_lifetime PRIVATE Qt6::Core fm-qt6 Threads::Threads ${CMAKE_DL_LIBS})
    add_test(NAME job-cancel-lifetime COMMAND tst_job_cancel_lifetime)
    # MALLOC_PERTURB_ poisons freed Job memory; tcache_count=0 makes glibc really poison it
    # (tcache-recycled chunks are not), so a late access cannot pass by luck.
    set_tests_properties(job-cancel-lifetime PROPERTIES TIMEOUT 60 LABELS "heavy;transfer"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;MALLOC_PERTURB_=165;GLIBC_TUNABLES=glibc.malloc.tcache_count=0;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
endif()

# Pixel tests of the Explorer chrome (frente chrome, fase 5): window grab at 1104x642 against the Windows measurements.
add_executable(tst_explorerchrome chrome/tst_explorerchrome.cpp)
target_include_directories(tst_explorerchrome PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_compile_definitions(tst_explorerchrome PRIVATE SELAWIK_DIR="${PROJECT_SOURCE_DIR}/fonts/selawik")
target_link_libraries(tst_explorerchrome PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME explorer-chrome COMMAND tst_explorerchrome)
# Pin the offscreen DPI inputs so QT_SCALE_FACTOR alone controls the test DPR.
set(_chrome_test_env
    "QT_QPA_PLATFORM=offscreen"
    "QT_LOGGING_RULES=qt.qpa.*=false"
    "LIBFMQT_OVERLAY_PREFIX=${_private_fm_prefix}"
    "LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}"
    "QT_SCREEN_SCALE_FACTORS="
    "QT_FONT_DPI=96"
    "QT_ENABLE_HIGHDPI_SCALING=1"
    "QT_USE_PHYSICAL_DPI=0"
    "QT_SCALE_FACTOR_ROUNDING_POLICY=PassThrough"
    "QT_DPI_ADJUSTMENT_POLICY=AdjustDpi")
set_tests_properties(explorer-chrome PROPERTIES TIMEOUT 120 ENVIRONMENT "EXPLORER_ICON_SET=fluent;${_chrome_test_env};QT_SCALE_FACTOR=1")
foreach(_dpr IN ITEMS 1.5 2)
    add_test(NAME explorer-command-dpr-${_dpr} COMMAND tst_explorerchrome annotatedCommandWidgetDpr)
    set_tests_properties(explorer-command-dpr-${_dpr} PROPERTIES TIMEOUT 30 ENVIRONMENT "${_chrome_test_env};QT_SCALE_FACTOR=${_dpr}")
endforeach()
# The icon row of the modern context menu against docs/fidelity/context-menu-modern-measurements.json (read at run time).
add_executable(tst_ctxiconrow chrome/tst_ctxiconrow.cpp)
target_include_directories(tst_ctxiconrow PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_compile_definitions(tst_ctxiconrow PRIVATE CTXROW_MEASUREMENTS="${PROJECT_SOURCE_DIR}/docs/fidelity/context-menu-modern-measurements.json")
target_link_libraries(tst_ctxiconrow PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME explorer-chrome-ctxrow COMMAND tst_ctxiconrow)
set_tests_properties(explorer-chrome-ctxrow PROPERTIES TIMEOUT 180 ENVIRONMENT "EXPLORER_ICON_SET=fluent;${_chrome_test_env};QT_SCALE_FACTOR=1")
foreach(_dpr IN ITEMS 1.5 2)
    add_test(NAME explorer-chrome-ctxrow-dpr-${_dpr} COMMAND tst_ctxiconrow buttonsPerTarget geometryAtScaledDpr)
    set_tests_properties(explorer-chrome-ctxrow-dpr-${_dpr} PROPERTIES TIMEOUT 120 ENVIRONMENT "EXPLORER_ICON_SET=fluent;${_chrome_test_env};QT_SCALE_FACTOR=${_dpr}")
endforeach()
# The LIST of the modern context menus (Windows 11 copy) against docs/fidelity/context-menu-modern-list.json (read at run time).
add_executable(tst_ctxmodernlist chrome/tst_ctxmodernlist.cpp)
target_include_directories(tst_ctxmodernlist PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_compile_definitions(tst_ctxmodernlist PRIVATE CTXLIST_REFERENCE="${PROJECT_SOURCE_DIR}/docs/fidelity/context-menu-modern-list.json")
target_link_libraries(tst_ctxmodernlist PRIVATE pcmanfm-core Qt6::Test)
set_target_properties(tst_ctxmodernlist PROPERTIES ENABLE_EXPORTS ON)   # the allocation counter of the cost slots binds the libraries' malloc to the test's
add_test(NAME explorer-ctxmenu-modernlist COMMAND tst_ctxmodernlist)
set_tests_properties(explorer-ctxmenu-modernlist PROPERTIES TIMEOUT 300 ENVIRONMENT "EXPLORER_ICON_SET=fluent;${_chrome_test_env};QT_SCALE_FACTOR=1")
foreach(_dpr IN ITEMS 1.5 2)
    add_test(NAME explorer-ctxmenu-modernlist-dpr-${_dpr} COMMAND tst_ctxmodernlist rowsMatchTheReference shortcutsSubmenusAndIconsOfEveryRow heightFollowsTheMeasuredFormula)
    set_tests_properties(explorer-ctxmenu-modernlist-dpr-${_dpr} PROPERTIES TIMEOUT 240 ENVIRONMENT "EXPLORER_ICON_SET=fluent;${_chrome_test_env};QT_SCALE_FACTOR=${_dpr}")
endforeach()
# Every row of the modern menu does what it says (real window, real clicks, fake programs that log their arguments): docs/fidelity/context-menu-modern-list.md 7.
add_executable(tst_ctxmodernrows chrome/tst_ctxmodernrows.cpp)
target_include_directories(tst_ctxmodernrows PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_ctxmodernrows PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME explorer-ctxmenu-rows COMMAND tst_ctxmodernrows)
set_tests_properties(explorer-ctxmenu-rows PROPERTIES TIMEOUT 300 ENVIRONMENT "EXPLORER_ICON_SET=fluent;${_chrome_test_env};QT_SCALE_FACTOR=1")
# Wave 21: the gear of the "Opcoes" item of the "..." menu against the Windows 11 glyph measured in the VM (both theme layers).
add_executable(tst_optionsicon chrome/tst_optionsicon.cpp)
target_include_directories(tst_optionsicon PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_optionsicon PRIVATE pcmanfm-core Qt6::Test Qt6::Svg)
target_compile_definitions(tst_optionsicon PRIVATE OPTIONS_ICON_SVG="${PROJECT_SOURCE_DIR}/icons/clean/source/icone-engrenagem.svg")
add_test(NAME explorer-options-icon COMMAND tst_optionsicon)
set_tests_properties(explorer-options-icon PROPERTIES TIMEOUT 120 ENVIRONMENT "EXPLORER_ICON_SET=fluent;${_chrome_test_env};QT_SCALE_FACTOR=1")
# Address bar (breadcrumb) mouse behaviour, derived from docs/fidelity/address-bar-behavior.md.
add_executable(tst_addressbar chrome/tst_addressbar.cpp)
target_include_directories(tst_addressbar PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_addressbar PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME explorer-addressbar COMMAND tst_addressbar)
set_tests_properties(explorer-addressbar PROPERTIES TIMEOUT 180 ENVIRONMENT "EXPLORER_ICON_SET=fluent;${_chrome_test_env};QT_SCALE_FACTOR=1")
# Breadcrumb flyout: worker-thread disk access, cache, remote/hung mounts, cancellation, keyboard and accessibility.
add_executable(tst_addressstart chrome/tst_addressstart.cpp)
target_include_directories(tst_addressstart PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_addressstart PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME explorer-addressstart COMMAND tst_addressstart)
set_tests_properties(explorer-addressstart PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 200)
foreach(_dpr IN ITEMS 1.5 2)
    add_test(NAME explorer-addressstart-dpr-${_dpr} COMMAND tst_addressstart)
    set_tests_properties(explorer-addressstart-dpr-${_dpr} PROPERTIES ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=${_dpr};QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}" TIMEOUT 200)
endforeach()

# Hover/pressed plates of the address row and the end of the address bar of the places that are not folders (VM: hover-plates.md, address-bar-by-folder.md).
# The pointer is the real one (QWindow events); the DPR entries use the 1920x1080-logical offscreen screens of the textfit sweep so that it is not clipped.
add_executable(tst_navhover chrome/tst_navhover.cpp)
target_include_directories(tst_navhover PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_navhover PRIVATE pcmanfm-core Qt6::Test)
foreach(_dpr IN ITEMS 1 1.5 2)
    if(_dpr STREQUAL "1")
        set(_nh_name explorer-navhover)
    else()
        set(_nh_name explorer-navhover-dpr-${_dpr})
    endif()
    add_test(NAME ${_nh_name} COMMAND tst_navhover)
    set_tests_properties(${_nh_name} PROPERTIES TIMEOUT 300 ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=${_dpr};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
endforeach()

# The first item of the address bar (icon, its chevron, the start of the text) at the same x in every kind of folder (docs/fidelity/address-first-crumb.md).
add_executable(tst_firstcrumb chrome/tst_firstcrumb.cpp)
target_include_directories(tst_firstcrumb PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_firstcrumb PRIVATE pcmanfm-core Qt6::Test)
foreach(_dpr IN ITEMS 1 1.5 2)
    if(_dpr STREQUAL "1")
        set(_fc_name explorer-firstcrumb)
    else()
        set(_fc_name explorer-firstcrumb-dpr-${_dpr})
    endif()
    add_test(NAME ${_fc_name} COMMAND tst_firstcrumb)
    set_tests_properties(${_fc_name} PROPERTIES TIMEOUT 400 ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=${_dpr};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
endforeach()

# Wave 24 integration: the live theme dropdown (w22) x the gear of the "···" menu and the new start of the address bar (w23) x Home > Filter (w22).
add_executable(tst_w24int w24int/tst_w24int.cpp)
target_include_directories(tst_w24int PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_w24int PRIVATE pcmanfm-core Qt6::Test Qt6::Svg)
target_compile_definitions(tst_w24int PRIVATE OPTIONS_ICON_SVG="${PROJECT_SOURCE_DIR}/icons/clean/source/icone-engrenagem.svg")
add_test(NAME explorer-w24int COMMAND tst_w24int)
set_tests_properties(explorer-w24int PROPERTIES TIMEOUT 240 ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=1;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")

add_executable(tst_addressbar_flyout chrome/tst_addressbar_flyout.cpp)
target_include_directories(tst_addressbar_flyout PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_addressbar_flyout PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME explorer-addressbar-flyout COMMAND tst_addressbar_flyout)
set_tests_properties(explorer-addressbar-flyout PROPERTIES TIMEOUT 240 ENVIRONMENT "EXPLORER_ICON_SET=fluent;${_chrome_test_env};QT_SCALE_FACTOR=1")
add_test(NAME selawik-manifest COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/fetch_selawik.py --check)
add_subdirectory(properties)
add_subdirectory(textfit)
add_subdirectory(transient)
add_subdirectory(i18n)
add_subdirectory(details)
add_subdirectory(integration)

# Optional window-manager verification of the Properties window on a PRIVATE nested Xephyr (never :0/:1): `-DEXPLORER_X11_TESTS=ON`,
# then `ctest -L x11`. Needs Xephyr, xprop, metacity (no compositor) and muffin (compositor), python3-xlib + PIL; absent tools => skipped (77).
option(EXPLORER_X11_TESTS "Add the optional private-Xephyr window-manager tests (ctest -L x11)" OFF)
if(EXPLORER_X11_TESTS)
    foreach(_wm none compositor)
        add_test(NAME props-window-x11-${_wm} COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/run_props_window_x11.sh $<TARGET_FILE:explorerqt> ${_wm} ${CMAKE_BINARY_DIR}/props-window-x11-${_wm})
        set_tests_properties(props-window-x11-${_wm} PROPERTIES LABELS "x11;optional" TIMEOUT 240 SKIP_RETURN_CODE 77 RUN_SERIAL TRUE
            ENVIRONMENT "LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
    endforeach()
endif()

# Rounded corners of the main window (offscreen pixel tests; the optional X11 verifier is registered there too).
add_subdirectory(windowshape)
add_subdirectory(msgbox)
add_subdirectory(fileprompts)
add_subdirectory(delpaths)
add_subdirectory(undo)
add_subdirectory(rename)
add_subdirectory(typeahead)
add_subdirectory(neterrors)
add_subdirectory(dialogskin)
add_subdirectory(filedialog)
add_subdirectory(dialogtheme)
add_subdirectory(defaultfm)
add_subdirectory(showitems)
add_subdirectory(openwith)
add_subdirectory(libraries)
add_subdirectory(a11yguard)
add_subdirectory(resetdefaults)
# the page tests inject a stand-in for pkexec and fake the signals through the test hooks (EXPLORER_TEST_HOOKS): not built in a distributable (Release) configuration
if(EXPLORER_TEST_HOOKS)
    add_subdirectory(portalprefs)
    # the restart box of the language page: the restart is a test hook, never a real one
    add_subdirectory(langprefs)
endif()
add_subdirectory(w12int)
add_subdirectory(w13int)
add_subdirectory(dialogs)
add_subdirectory(attrjob)
add_subdirectory(transferdlg)
add_subdirectory(cosm)
add_subdirectory(w17int)
add_subdirectory(libfmdata)
add_subdirectory(startup)
add_subdirectory(w19int)
add_subdirectory(w27int)
# uses the Windows-icon test hooks (EXPLORER_TEST_HOOKS): not built in a distributable (Release) configuration
if(EXPLORER_TEST_HOOKS)
    add_subdirectory(w28perf)
    add_subdirectory(boot)   # w39: start-up reads (zoneinfo walk, catalogue opens)
    add_subdirectory(thumbcache)   # w78: purge of the freedesktop thumbnail cache
endif()

add_subdirectory(legacy)

# Wave 29: English is the default interface language now (Application::init reads [UI] Language / EXPLORERQT_LANG). The tests written before it were
# measured in the desktop's language (pt_BR / C), so every test of the tree runs with EXPLORERQT_LANG=system (and so does every QProcess child, which
# inherits it). i18n-language sets its own environment per child and is left alone. Needs CMake >= 3.28 (DIRECTORY of get/set_property(TEST)).
function(explorer_pin_test_language dir)
    get_property(_subdirs DIRECTORY ${dir} PROPERTY SUBDIRECTORIES)
    get_property(_tests DIRECTORY ${dir} PROPERTY TESTS)
    foreach(_t IN LISTS _tests)
        get_property(_env TEST ${_t} DIRECTORY ${dir} PROPERTY ENVIRONMENT)
        if(NOT _t STREQUAL "i18n-language" AND NOT _env MATCHES "EXPLORERQT_LANG=")
            set_property(TEST ${_t} DIRECTORY ${dir} APPEND PROPERTY ENVIRONMENT "EXPLORERQT_LANG=system")
        endif()
    endforeach()
    foreach(_d IN LISTS _subdirs)
        explorer_pin_test_language(${_d})
    endforeach()
endfunction()
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.28)
    cmake_language(DEFER DIRECTORY ${PROJECT_SOURCE_DIR} CALL explorer_pin_test_language ${PROJECT_SOURCE_DIR})
else()
    message(WARNING "CMake < 3.28: the tests are not pinned to EXPLORERQT_LANG=system; run them with EXPLORERQT_LANG=system exported")
endif()
