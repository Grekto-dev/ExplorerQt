# SPDX-License-Identifier: GPL-2.0-or-later
# Common file dialog (Open / Save as / Select folder), docs/fidelity/file-dialog-design.md. One QtTest binary per batch:
#   tst_fdcore (FD-1 logic, no GUI) · tst_filedialog (FD-2a API / states) · tst_fdparts (FD-2b) · tst_fdfooter (FD-2c) · tst_fdlook (FD-4).
# L0 scaffold: the five binaries are empty (they only prove that the units link). Each batch edits ONLY its own tst_*.cpp (+ its CTest line below).
# QtTest binaries linking pcmanfm-core see QT_NO_KEYWORDS: `private Q_SLOTS:`, `Q_SIGNALS`, `Q_EMIT`. ui_*.h of pcmanfm-core are generated for it:
# these targets must not run uic again (AUTOUIC OFF).
set(_fd_env "EXPLORER_ICON_SET=fluent;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
function(fd_add_test target ctest_name)
    add_executable(${target} ${target}.cpp)
    target_compile_options(${target} PRIVATE -fexceptions)
    set_target_properties(${target} PROPERTIES AUTOUIC OFF)
    target_include_directories(${target} PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/textfit)
    target_link_libraries(${target} PRIVATE pcmanfm-core Qt6::Test)
    add_test(NAME ${ctest_name} COMMAND ${target})
    set_tests_properties(${ctest_name} PROPERTIES TIMEOUT 600
        ENVIRONMENT "${_fd_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr1.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=1")
endfunction()

fd_add_test(tst_fdcore fd-core)
fd_add_test(tst_fdcli fd-cli)   # FD-5: argv parsing / formats / exit codes of `--file-dialog` (the real process: tests/test_cli.py)
# What the Type combo shows for case-insensitive globs (`*.svg`, not `*.svg (*.[sS][vV][gG])`), through the portal conversions + the real dialog.
fd_add_test(tst_fdfilterlabel fd-filter-label)
target_sources(tst_fdfilterlabel PRIVATE ${PROJECT_SOURCE_DIR}/portal/portalconvert.cpp)
target_include_directories(tst_fdfilterlabel PRIVATE ${PROJECT_SOURCE_DIR}/portal)
target_link_libraries(tst_fdfilterlabel PRIVATE Qt6::DBus)
fd_add_test(tst_fdmemory fd-memory)   # W31-persist: the window memory file (validation, merge, locking, links, permissions)
# the mutations (WILL_FAIL): no lock / the whole file rewritten with only our key must break the slots above
foreach(_m nolock wholefile)
    add_test(NAME fd-memory-mutation-${_m} COMMAND tst_fdmemory)
    set_tests_properties(fd-memory-mutation-${_m} PROPERTIES WILL_FAIL TRUE TIMEOUT 120
        ENVIRONMENT "${_fd_env};QT_QPA_PLATFORM=offscreen;FDMEM_MUTATE=${_m}")
endforeach()
fd_add_test(tst_filedialog filedialog-api)
target_compile_definitions(tst_filedialog PRIVATE EXPLORER_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")   # FD-10: the measured geometry is the English dialog
target_link_libraries(tst_filedialog PRIVATE Qt6::Svg)   # the reference of the window / title icon slots: the packaged SVG rendered by QtSvg
target_compile_definitions(tst_filedialog PRIVATE EXPLORER_APP_ICON_SVG="${PROJECT_SOURCE_DIR}/packaging/icons/qt/explorerqt.svg")
# FD-2a: the same binary at DPR 2 (QT_SCALE_FACTOR; the 3840x2160 device screen of the textfit offscreen config is 1920x1080 logical)
add_test(NAME filedialog-api-dpr2 COMMAND tst_filedialog)
set_tests_properties(filedialog-api-dpr2 PROPERTIES TIMEOUT 600
    ENVIRONMENT "${_fd_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr2.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=2")
fd_add_test(tst_fdparts fd-parts)
# FD-2b: tst_fdparts defines g_file_query_info (a folder that does not answer) and must export it so that libfm-qt6.so binds to it; the same binary also
# runs at DPR 1.5 and 2 (geometry and pixel slots; the mouse slots skip themselves there: the offscreen screen is 800x600 device pixels).
set_target_properties(tst_fdparts PROPERTIES ENABLE_EXPORTS ON)
foreach(_fd_dpr 1.5 2)
    string(REPLACE "." "" _fd_tag "${_fd_dpr}")
    add_test(NAME fd-parts-dpr${_fd_tag} COMMAND tst_fdparts)
    set_tests_properties(fd-parts-dpr${_fd_tag} PROPERTIES TIMEOUT 600
        ENVIRONMENT "${_fd_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_fd_dpr}.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_fd_dpr}")
endforeach()
fd_add_test(tst_fdfooter fd-footer)
target_compile_definitions(tst_fdfooter PRIVATE EXPLORER_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")   # FD-10: the Save label of the real en / pt_BR / de catalogues
fd_add_test(tst_fdlook filedialog-look)
target_compile_definitions(tst_fdlook PRIVATE EXPLORER_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")   # FD-10: the real en / pt_BR / de catalogues
# FD-4: the same binary across DPR x font scale (QT_SCALE_FACTOR / TEXTFIT_FONT_SCALE, as dialogskin-*): every slot per DPR, and the text-fit + overlap +
# longer-translation + RTL sweep per DPR x font 100 / 120 / 150 %. TIMEOUT 600 (item 37(h): a loaded machine takes minutes over many qWait).
foreach(_fd_dpr IN ITEMS 1 1.5 2)
    add_test(NAME filedialog-dpr-${_fd_dpr} COMMAND tst_fdlook)
    set_tests_properties(filedialog-dpr-${_fd_dpr} PROPERTIES TIMEOUT 600
        ENVIRONMENT "${_fd_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_fd_dpr}.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_fd_dpr}")
    foreach(_fd_font IN ITEMS 1 1.2 1.5)
        add_test(NAME filedialog-textfit-dpr${_fd_dpr}-font${_fd_font} COMMAND tst_fdlook textFitMatrix)
        set_tests_properties(filedialog-textfit-dpr${_fd_dpr}-font${_fd_font} PROPERTIES TIMEOUT 600
            ENVIRONMENT "${_fd_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_fd_dpr}.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_fd_dpr};TEXTFIT_FONT_SCALE=${_fd_font}")
    endforeach()
endforeach()
# A small screen (700x500): the 981x690 opening size is limited by the screen like any window (never under the minimum).
file(WRITE ${CMAKE_BINARY_DIR}/tests/filedialog/offscreen-small.json "{\"screens\": [{\"name\": \"small\", \"x\": 0, \"y\": 0, \"width\": 700, \"height\": 500, \"logicalDpi\": 96, \"logicalBaseDpi\": 96, \"dpr\": 1}]}\n")
add_test(NAME filedialog-smallscreen COMMAND tst_fdlook aSmallScreenLimitsTheOpeningSize)
set_tests_properties(filedialog-smallscreen PROPERTIES TIMEOUT 300
    ENVIRONMENT "${_fd_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/filedialog/offscreen-small.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=1")
fd_add_test(tst_fdcallers fd-callers)   # FD-3: every real caller opens ExplorerFileDialog (menu editor, shortcut dialog, "Abrir com" picker) + EXPLORER_FILE_DIALOG=qt

# W31-icons: the dialog follows the icon theme chosen in the app, inside the app and through the real `explorerqt --file-dialog` process (private HOME, private
# settings.conf, SYNTHETIC Windows icons served through the test hooks). Needs EXPLORER_TEST_HOOKS; not EXPLORER_ICON_SET (the profile decides).
if(EXPLORER_TEST_HOOKS)
    add_executable(tst_fdicons tst_fdicons.cpp)
    target_compile_options(tst_fdicons PRIVATE -fexceptions)
    set_target_properties(tst_fdicons PROPERTIES AUTOUIC OFF)
    target_include_directories(tst_fdicons PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/common)
    target_link_libraries(tst_fdicons PRIVATE pcmanfm-core Qt6::Test Qt6::Network Qt6::Svg)
    target_compile_definitions(tst_fdicons PRIVATE EXPLORER_APP_ICON_SVG="${PROJECT_SOURCE_DIR}/packaging/icons/qt/explorerqt.svg")
    target_compile_definitions(tst_fdicons PRIVATE EXPLORERQT_BINARY="$<TARGET_FILE:explorerqt>"
        WINDOWS_ICONS_MANIFEST_JSON="${PROJECT_SOURCE_DIR}/pcmanfm/data/windows-icons-manifest.json")
    add_dependencies(tst_fdicons explorerqt)
    add_test(NAME fd-icons COMMAND tst_fdicons)
    # helper of portal/tests/test_profile.py: the same synthetic set, written to a data home the portal sandbox owns (the real backend + the real CLI read it)
    add_executable(fd_synth_icons fd_synth_icons.cpp)
    target_compile_options(fd_synth_icons PRIVATE -fexceptions)
    set_target_properties(fd_synth_icons PROPERTIES AUTOUIC OFF)
    target_include_directories(fd_synth_icons PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/common)
    target_link_libraries(fd_synth_icons PRIVATE pcmanfm-core Qt6::Network)
    target_compile_definitions(fd_synth_icons PRIVATE WINDOWS_ICONS_MANIFEST_JSON="${PROJECT_SOURCE_DIR}/pcmanfm/data/windows-icons-manifest.json")
    set_tests_properties(fd-icons PROPERTIES TIMEOUT 600
        ENVIRONMENT "QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr1.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=1")
    # The navigation pane of the dialog is the pane of the main window: the app in this process, the real `--file-dialog` in another, one private profile.
    fd_add_test(tst_fdnavsync fd-nav-sync)
    target_compile_definitions(tst_fdnavsync PRIVATE EXPLORERQT_BINARY="$<TARGET_FILE:explorerqt>" HUNG_FUSE_SCRIPT="${PROJECT_SOURCE_DIR}/tests/startup/hung_fuse_ns.py")
    add_dependencies(tst_fdnavsync explorerqt)
    # W70: thumbnails in the dialog (any mode, only the rows on screen, the option, the cache limits) + the bench behind the numbers of file-dialog-parts.md.
    # The hooks give it the loader's counters; the real `--file-dialog` process is the one of the build.
    fd_add_test(tst_fdthumbs fd-thumbs)
    target_compile_definitions(tst_fdthumbs PRIVATE EXPLORERQT_BINARY="$<TARGET_FILE:explorerqt>")
    add_dependencies(tst_fdthumbs explorerqt)
    foreach(_fd_dpr 1.5 2)
        string(REPLACE "." "" _fd_tag "${_fd_dpr}")
        add_test(NAME fd-thumbs-dpr${_fd_tag} COMMAND tst_fdthumbs)
        set_tests_properties(fd-thumbs-dpr${_fd_tag} PROPERTIES TIMEOUT 600
            ENVIRONMENT "${_fd_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_fd_dpr}.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_fd_dpr}")
    endforeach()
endif()
