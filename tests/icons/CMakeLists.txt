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
    add_test(NAME clean-app COMMAND tst_cleanapp)
    set_tests_properties(clean-app PROPERTIES TIMEOUT 60
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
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
    # Per-family tests (test_clean_d1..d6.py) that pass on the merged tree. A family test written for its own isolated
    # worktree (it lists "its" files, rebuilds only its own fragment...) fails here and must be fixed by its author before it is
    # added to this list (see docs/fidelity/icons-clean.md, "Testes"): d1, d2 and d4 are such tests as of this merge.
    set(CLEAN_FAMILY_TESTS_MERGED d3)
    foreach(_family ${CLEAN_FAMILY_TESTS_MERGED})
        if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/test_clean_${_family}.py")
            add_test(NAME clean-${_family} COMMAND ${Python3_EXECUTABLE} -m unittest discover -s ${CMAKE_CURRENT_LIST_DIR} -p "test_clean_${_family}.py" -v)
            set_tests_properties(clean-${_family} PROPERTIES TIMEOUT 120)
        endif()
    endforeach()
endif()
