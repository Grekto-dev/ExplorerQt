# SPDX-License-Identifier: GPL-2.0-or-later
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    cmake_minimum_required(VERSION 3.21)
    project(explorericons-tests LANGUAGES CXX)
    set(CMAKE_CXX_STANDARD 17)
    add_compile_definitions(QT_NO_CAST_FROM_ASCII QT_NO_CAST_TO_ASCII QT_USE_QSTRINGBUILDER)
    enable_testing()
endif()
set(CMAKE_AUTOMOC ON)
find_package(Qt6 6.8.3 REQUIRED COMPONENTS Core Gui Widgets Test)
set(REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
file(GLOB_RECURSE ICON_FILES CONFIGURE_DEPENDS "${REPO_ROOT}/icons/explorer/*")
include("${REPO_ROOT}/icons/fluent/FluentTheme.cmake")
explorer_generate_fluent_theme("${CMAKE_CURRENT_BINARY_DIR}/fluent-theme" FLUENT_THEME_FILES)
include("${REPO_ROOT}/icons/clean/CleanTheme.cmake")
explorer_generate_clean_theme("${CMAKE_CURRENT_BINARY_DIR}/redrawn-theme" REDRAWN_THEME_FILES)
add_executable(tst_explorericons tst_explorericons.cpp ${REPO_ROOT}/pcmanfm/explorericons.cpp ${REPO_ROOT}/pcmanfm/explorericonframe.cpp ${REPO_ROOT}/pcmanfm/explorerwindowsicons.cpp ${REPO_ROOT}/pcmanfm/exploreranimation.cpp
    ${REPO_ROOT}/pcmanfm/exploreranimationpolicy.cpp ${REPO_ROOT}/pcmanfm/explorerpopupmotion.cpp)   # styleMenu() attaches the popup fades
qt6_add_resources(tst_explorericons fluent_icons PREFIX "/icons" BASE "${CMAKE_CURRENT_BINARY_DIR}/fluent-theme" FILES ${FLUENT_THEME_FILES})
qt6_add_resources(tst_explorericons redrawn_icons PREFIX "/icons" BASE "${CMAKE_CURRENT_BINARY_DIR}/redrawn-theme" FILES ${REDRAWN_THEME_FILES})
target_compile_definitions(tst_explorericons PRIVATE FLUENT_MAPPING_JSON="${REPO_ROOT}/icons/fluent/mapping.json")
qt6_add_resources(tst_explorericons explorer_icons PREFIX "/icons/explorerqt" BASE "${REPO_ROOT}/icons/explorer" FILES ${ICON_FILES})
target_include_directories(tst_explorericons PRIVATE "${REPO_ROOT}/pcmanfm")
target_include_directories(tst_explorericons PRIVATE "${Qt6Gui_PRIVATE_INCLUDE_DIRS}")   # qpa/qplatformnativeinterface.h (popup fades)
target_link_libraries(tst_explorericons PRIVATE Qt6::Widgets Qt6::Test fm-qt6)   # fm-qt6 brings GIO and xcb, as for pcmanfm-core
add_test(NAME explorer-icons COMMAND tst_explorericons)
set_tests_properties(explorer-icons PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)

# Real Application::init() + MainWindow: only when the production core is part of this build.
if(TARGET pcmanfm-core)
    add_executable(tst_fluentapp tst_fluentapp.cpp)
    target_link_libraries(tst_fluentapp PRIVATE pcmanfm-core Qt6::Test)
    target_compile_definitions(tst_fluentapp PRIVATE FLUENT_PALETTE_JSON="${REPO_ROOT}/icons/fluent/palette.json")
    add_test(NAME fluent-app COMMAND tst_fluentapp)
    set_tests_properties(fluent-app PROPERTIES TIMEOUT 90
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
    # The Windows icon theme (docs/fidelity/icon-themes.md): manifest, cache verification, downloader against a loopback server with SYNTHETIC
    # icons, live apply. Needs the test hooks of pcmanfm-core (-DEXPLORER_TEST_HOOKS=ON, the default with BUILD_TESTING).
    if(EXPLORER_TEST_HOOKS)
        add_executable(tst_windowsicons tst_windowsicons.cpp)
        target_include_directories(tst_windowsicons PRIVATE ${REPO_ROOT}/pcmanfm ${REPO_ROOT}/tests/common)
        target_link_libraries(tst_windowsicons PRIVATE pcmanfm-core Qt6::Test Qt6::Network)
        # Local table of the three layers (not a test, not installed): dump_role_table <roles.json> <out> <icons-windows dir>
        add_executable(dump_role_table dump_role_table.cpp)
        target_include_directories(dump_role_table PRIVATE ${REPO_ROOT}/pcmanfm)
        target_link_libraries(dump_role_table PRIVATE pcmanfm-core)
        # Not a test: the measured inventory of docs/fidelity/icon-sizing.md (contact sheets + CSV), see tests/iconsizing/iconsheet.cpp.
        add_executable(iconsheet ${REPO_ROOT}/tests/iconsizing/iconsheet.cpp)
        target_include_directories(iconsheet PRIVATE ${REPO_ROOT}/pcmanfm)
        target_link_libraries(iconsheet PRIVATE pcmanfm-core)
        # Wave 25: one frame per icon category in every layer and theme (docs/fidelity/icon-sizing.md).
        add_executable(tst_iconsizing ${REPO_ROOT}/tests/iconsizing/tst_iconsizing.cpp)
        target_include_directories(tst_iconsizing PRIVATE ${REPO_ROOT}/pcmanfm ${REPO_ROOT}/tests/common)
        target_link_libraries(tst_iconsizing PRIVATE pcmanfm-core Qt6::Test Qt6::Network)
        target_compile_definitions(tst_iconsizing PRIVATE ROLE_CATEGORIES_JSON="${REPO_ROOT}/tools/icons/role-categories.json")
        add_test(NAME icon-sizing COMMAND tst_iconsizing)
        set_tests_properties(icon-sizing PROPERTIES TIMEOUT 600
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
        # w41: the system drive of the Windows theme is the owner's Tux-on-a-drive art (manifest of 40 files, old 41-file cache, QtSvg vs the reference renderer).
        add_executable(tst_tuxdrive tst_tuxdrive.cpp)
        target_include_directories(tst_tuxdrive PRIVATE ${REPO_ROOT}/pcmanfm)
        target_link_libraries(tst_tuxdrive PRIVATE pcmanfm-core Qt6::Test Qt6::Svg)
        target_compile_definitions(tst_tuxdrive PRIVATE TUX_REFERENCE_DIR="${CMAKE_CURRENT_LIST_DIR}/data/tux-reference"
            SHIPPED_DRIVE_SYSTEM_SVG="${REPO_ROOT}/icons/clean/svg/drive-system.svg" SHIPPED_MANIFEST_JSON="${REPO_ROOT}/pcmanfm/data/windows-icons-manifest.json")
        add_test(NAME tux-drive COMMAND tst_tuxdrive)
        set_tests_properties(tux-drive PROPERTIES TIMEOUT 240
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
        add_test(NAME windows-icons COMMAND tst_windowsicons)
        set_tests_properties(windows-icons PROPERTIES TIMEOUT 240
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
        # The popup, the live switch in open windows, both settings pages, the settings key and the start-up fallback.
        add_executable(tst_windowstheme tst_windowstheme.cpp)
        target_include_directories(tst_windowstheme PRIVATE ${REPO_ROOT}/pcmanfm ${REPO_ROOT}/tests/common)
        target_link_libraries(tst_windowstheme PRIVATE pcmanfm-core Qt6::Test Qt6::Network)
        target_compile_definitions(tst_windowstheme PRIVATE EXPLORER_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm" REDRAWN_MAPPING_JSON="${REPO_ROOT}/icons/clean/mapping.json")
        add_test(NAME windows-theme COMMAND tst_windowstheme)
        set_tests_properties(windows-theme PROPERTIES TIMEOUT 240
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
        # p19: the icon of "Open in Terminal": the opened menus (classic, modern, navigation pane, This PC) against the SVG, in both icon themes and schemes.
        add_executable(tst_terminalicon tst_terminalicon.cpp)
        target_include_directories(tst_terminalicon PRIVATE ${REPO_ROOT}/pcmanfm ${REPO_ROOT}/tests/common)
        target_link_libraries(tst_terminalicon PRIVATE pcmanfm-core Qt6::Test Qt6::Network Qt6::Svg)
        target_compile_definitions(tst_terminalicon PRIVATE CLEAN_SVG_DIR="${REPO_ROOT}/icons/clean/svg")
        add_test(NAME terminal-icon COMMAND tst_terminalicon)
        set_tests_properties(terminal-icon PROPERTIES TIMEOUT 240
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
        # The icons of the commands of the selection: the real bar, "···" and the context menu against the SVG, in both icon themes and schemes.
        add_executable(tst_commandicons tst_commandicons.cpp)
        target_include_directories(tst_commandicons PRIVATE ${REPO_ROOT}/pcmanfm ${REPO_ROOT}/tests/common)
        target_link_libraries(tst_commandicons PRIVATE pcmanfm-core Qt6::Test Qt6::Network Qt6::Svg)
        target_compile_definitions(tst_commandicons PRIVATE CLEAN_SVG_DIR="${REPO_ROOT}/icons/clean/svg")
        add_test(NAME command-icons COMMAND tst_commandicons)
        set_tests_properties(command-icons PROPERTIES TIMEOUT 240
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FONT_DPI=96;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
        # The popup at the three device pixel ratios: text fit and contrast measured on the pixels of the real window.
        foreach(_dpr IN ITEMS 1.5 2)
            set(_cfg "${CMAKE_CURRENT_BINARY_DIR}/offscreen-dpr${_dpr}.json")
            set(_w_1.5 2880)
            set(_w_2 3840)
            set(_h_1.5 1620)
            set(_h_2 2160)
            set(_w ${_w_${_dpr}})
            set(_h ${_h_${_dpr}})
            file(WRITE "${_cfg}" "{\"screens\": [{\"name\": \"w15\", \"x\": 0, \"y\": 0, \"width\": ${_w}, \"height\": ${_h}, \"logicalDpi\": 96, \"logicalBaseDpi\": 96, \"dpr\": 1}]}\n")
            add_test(NAME windows-theme-popup-dpr-${_dpr} COMMAND tst_windowstheme
                theDisclaimerSaysWhatTheUserMustKnowInPortuguese theDisclaimerIsLegibleAndFitsInLightAndDark cancelIsTheDefaultAndEscCancels anEnterInTheFirst400MillisecondsIsSwallowed)
            set_tests_properties(windows-theme-popup-dpr-${_dpr} PROPERTIES TIMEOUT 120
                ENVIRONMENT "QT_QPA_PLATFORM=offscreen:configfile=${_cfg};QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr};QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
            add_test(NAME terminal-icon-dpr-${_dpr} COMMAND tst_terminalicon everyMenuShowsTheDrawing theDrawingIsLegibleOnBothMenus)
            set_tests_properties(terminal-icon-dpr-${_dpr} PROPERTIES TIMEOUT 240
                ENVIRONMENT "QT_QPA_PLATFORM=offscreen:configfile=${_cfg};QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr};QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
            add_test(NAME command-icons-dpr-${_dpr} COMMAND tst_commandicons theBarAndEveryMenuShowTheSameDrawing)
            set_tests_properties(command-icons-dpr-${_dpr} PROPERTIES TIMEOUT 240
                ENVIRONMENT "QT_QPA_PLATFORM=offscreen:configfile=${_cfg};QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr};QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
        endforeach()
    endif()
endif()
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    # No Windows icon in the repository, the manifest policy, the Fluent MIT attribution, the removed clean theme (docs/fidelity/icon-themes.md).
    add_test(NAME windows-icons-contract COMMAND ${Python3_EXECUTABLE} -m unittest discover -s ${CMAKE_CURRENT_LIST_DIR} -p "test_windows_icons.py" -v)
    set_tests_properties(windows-icons-contract PROPERTIES TIMEOUT 120)
    # w41: what the built executable carries (the package ships it): the Tux drive art and the 40-file manifest, byte for byte.
    if(TARGET explorerqt)
        add_test(NAME tux-drive-packaged COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_LIST_DIR}/test_tux_in_binary.py -v)
        set_tests_properties(tux-drive-packaged PROPERTIES TIMEOUT 120
            ENVIRONMENT "EXPLORER_BINARY=$<TARGET_FILE:explorerqt>;EXPLORER_REDRAWN_THEME=${CMAKE_BINARY_DIR}/redrawn-theme")
    endif()
    add_test(NAME icon-frames-table COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_LIST_DIR}/../../tools/icons/gen_icon_frames.py --check)
    set_tests_properties(icon-frames-table PROPERTIES TIMEOUT 60)
    add_test(NAME fluent-icons-contract COMMAND ${Python3_EXECUTABLE} -m unittest discover -s ${CMAKE_CURRENT_LIST_DIR} -p "test_fluent_icons.py" -v)
    set_tests_properties(fluent-icons-contract PROPERTIES TIMEOUT 120)
endif()
