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
add_executable(tst_explorericons tst_explorericons.cpp ${REPO_ROOT}/pcmanfm/explorericons.cpp ${REPO_ROOT}/pcmanfm/exploreranimation.cpp)
qt6_add_resources(tst_explorericons fluent_icons PREFIX "/icons" BASE "${CMAKE_CURRENT_BINARY_DIR}/fluent-theme" FILES ${FLUENT_THEME_FILES})
target_compile_definitions(tst_explorericons PRIVATE FLUENT_MAPPING_JSON="${REPO_ROOT}/icons/fluent/mapping.json")
qt6_add_resources(tst_explorericons explorer_icons PREFIX "/icons/win11-explorer-qt" BASE "${REPO_ROOT}/icons/explorer" FILES ${ICON_FILES})
target_include_directories(tst_explorericons PRIVATE "${REPO_ROOT}/pcmanfm")
target_link_libraries(tst_explorericons PRIVATE Qt6::Widgets Qt6::Test)
add_test(NAME explorer-icons COMMAND tst_explorericons)
set_tests_properties(explorer-icons PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)

# Clean-room theme: the same explorericons.cpp compiled with EXPLORER_ICON_THEME_CLEAN (what -DEXPLORER_ICON_THEME=clean does to
# pcmanfm-core) against a SYNTHETIC theme generated from tests/icons/fixtures/clean (no real icon, no reference image).
include("${REPO_ROOT}/icons/clean/CleanTheme.cmake")
explorer_generate_clean_theme("${CMAKE_CURRENT_BINARY_DIR}/clean-theme-fixture" CLEAN_FIXTURE_FILES "${CMAKE_CURRENT_LIST_DIR}/fixtures/clean")
add_executable(tst_cleanicons tst_cleanicons.cpp ${REPO_ROOT}/pcmanfm/explorericons.cpp ${REPO_ROOT}/pcmanfm/exploreranimation.cpp)
qt6_add_resources(tst_cleanicons fluent_icons PREFIX "/icons" BASE "${CMAKE_CURRENT_BINARY_DIR}/fluent-theme" FILES ${FLUENT_THEME_FILES})
qt6_add_resources(tst_cleanicons clean_icons PREFIX "/icons" BASE "${CMAKE_CURRENT_BINARY_DIR}/clean-theme-fixture" FILES ${CLEAN_FIXTURE_FILES})
qt6_add_resources(tst_cleanicons explorer_icons PREFIX "/icons/win11-explorer-qt" BASE "${REPO_ROOT}/icons/explorer" FILES ${ICON_FILES})
target_compile_definitions(tst_cleanicons PRIVATE EXPLORER_ICON_THEME_CLEAN=1)
target_include_directories(tst_cleanicons PRIVATE "${REPO_ROOT}/pcmanfm")
target_link_libraries(tst_cleanicons PRIVATE Qt6::Widgets Qt6::Test)
add_test(NAME clean-icons COMMAND tst_cleanicons)
set_tests_properties(clean-icons PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)

# Real Application::init() + MainWindow: only when the production core is part of this build.
if(TARGET pcmanfm-core)   # tst_fluentapp pins EXPLORER_ICON_SET=fluent itself (both sets are in the binary); clean-app covers the clean set
    add_executable(tst_fluentapp tst_fluentapp.cpp)
    target_link_libraries(tst_fluentapp PRIVATE pcmanfm-core Qt6::Test)
    target_compile_definitions(tst_fluentapp PRIVATE FLUENT_PALETTE_JSON="${REPO_ROOT}/icons/fluent/palette.json")
    add_test(NAME fluent-app COMMAND tst_fluentapp)
    set_tests_properties(fluent-app PROPERTIES TIMEOUT 90
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
endif()
if(TARGET pcmanfm-core AND EXPLORER_ICON_THEME STREQUAL "clean")
    add_executable(tst_cleanapp tst_cleanapp.cpp)
    target_link_libraries(tst_cleanapp PRIVATE pcmanfm-core Qt6::Test)
    target_compile_definitions(tst_cleanapp PRIVATE CLEAN_MAPPING_JSON="${REPO_ROOT}/icons/clean/mapping.json" CLEAN_PALETTE_JSON="${REPO_ROOT}/icons/clean/palette.json")
    add_test(NAME clean-app COMMAND tst_cleanapp)
    set_tests_properties(clean-app PROPERTIES TIMEOUT 180
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
    # Physical-box fit, un-quantised DPR cache key and resolver parity at integer DPR; needs the Clean resources, so dual build only.
    add_executable(tst_cleandpr tst_cleandpr.cpp)
    target_link_libraries(tst_cleandpr PRIVATE pcmanfm-core Qt6::Test)
    add_test(NAME clean-dpr COMMAND tst_cleandpr)
    set_tests_properties(clean-dpr PROPERTIES TIMEOUT 90
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORMTHEME=;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
    # QtSvg (the renderer of the product) rasterises the generated clean theme for clean-d1-qt below: QtSvg ignores constructs that rsvg
    # honours (clip-path, mask), so colours must be audited on ITS pixels. Same path as ThemedSvgEngine: QIcon -> QSvgIconEngine -> pixmap.
    add_executable(qt_svg_raster ${REPO_ROOT}/tools/icons/drivers/qt_svg_raster.cpp)
    target_link_libraries(qt_svg_raster PRIVATE Qt6::Gui)
endif()
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME fluent-icons-contract COMMAND ${Python3_EXECUTABLE} -m unittest discover -s ${CMAKE_CURRENT_LIST_DIR} -p "test_fluent_icons.py" -v)
    set_tests_properties(fluent-icons-contract PROPERTIES TIMEOUT 120)
    add_test(NAME clean-icons-contract COMMAND ${Python3_EXECUTABLE} -m unittest discover -s ${CMAKE_CURRENT_LIST_DIR} -p "test_clean_icons.py" -v)
    set_tests_properties(clean-icons-contract PROPERTIES TIMEOUT 120)
    # State of the MERGED icons/clean tree (merge_fragments --check, INVENTORY_TARGETS current, cleanroom_check, deterministic
    # theme build, no duplicate alias, files <-> mapping <-> provenance). Names nothing: stays valid as d5/d6/refinements merge in.
    add_test(NAME clean-merged COMMAND ${Python3_EXECUTABLE} -m unittest discover -s ${CMAKE_CURRENT_LIST_DIR} -p "test_clean_merged.py" -v)
    set_tests_properties(clean-merged PROPERTIES TIMEOUT 120)
    # All seven family contracts (d7 = addressbar) run on the merged tree; a missing suite is a configure error.
    foreach(_family d1 d2 d3 d4 d5 d6 d7)
        set(_family_test "${CMAKE_CURRENT_LIST_DIR}/test_clean_${_family}.py")
        if(NOT EXISTS "${_family_test}")
            message(FATAL_ERROR "Missing clean icon family contract: ${_family_test}")
        endif()
        add_test(NAME clean-${_family} COMMAND ${Python3_EXECUTABLE} "${_family_test}")
        set_tests_properties(clean-${_family} PROPERTIES TIMEOUT 120)
    endforeach()
    # Colour accuracy of the SHIPPED folder family (generated theme) against the measured numbers of the VM crops and the user's
    # reference picture (tolerances declared in the file); also rejects the 36a0bf7 product paints.
    add_test(NAME clean-d1-colors COMMAND ${Python3_EXECUTABLE} -m unittest discover -s ${CMAKE_CURRENT_LIST_DIR} -p "test_clean_d1_colors.py" -v)
    set_tests_properties(clean-d1-colors PROPERTIES TIMEOUT 120)
    # The same colour contract, and the whole theme, as QtSvg 6.8.3 draws it (dual build only: it needs the generated clean theme and the
    # QtSvg helper). Fails when a construct QtSvg ignores (clip-path, mask, ...) changes the picture, e.g. the flat brown folder panel.
    if(TARGET qt_svg_raster)
        set(_qt_plugin_dir "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_PLUGINS}")
        add_test(NAME clean-d1-qt COMMAND ${Python3_EXECUTABLE} -m unittest discover -s ${CMAKE_CURRENT_LIST_DIR} -p "test_clean_d1_qt.py" -v)
        set_tests_properties(clean-d1-qt PROPERTIES TIMEOUT 900
            ENVIRONMENT "D1_QT_RASTER=$<TARGET_FILE:qt_svg_raster>;D1_THEME_DIR=${CMAKE_BINARY_DIR}/clean-theme;D1_REQUIRE_QT=1;QT_QPA_PLATFORM=offscreen;QT_PLUGIN_PATH=${_qt_plugin_dir}")
    endif()
endif()
