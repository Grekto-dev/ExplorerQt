cmake_minimum_required(VERSION 3.18.0 FATAL_ERROR)
# CMP0000: Call the cmake_minimum_required() command at the beginning of the top-level
# CMakeLists.txt file even before calling the project() command.
# The cmake_minimum_required(VERSION) command implicitly invokes the cmake_policy(VERSION)
# command to specify that the current project code is written for the given range of CMake
# versions.
project(explorerqt)

# Single source of the fork version: About, --version, the man page and (read from this very line by
# scripts/make-deb.sh, with "-" -> "~" for Debian) the .deb. Keep this line's exact shape.
set(EXPLORERQT_VERSION "0.3.4")

# Short commit of the build (shown by the About page when git is available; empty otherwise). Only exploreraboutdialog.cpp sees it.
execute_process(COMMAND git -C "${CMAKE_CURRENT_SOURCE_DIR}" rev-parse --short=7 HEAD
    OUTPUT_VARIABLE EXPLORERQT_GIT_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE _eqt_git_rc)
if(NOT _eqt_git_rc EQUAL 0)
    set(EXPLORERQT_GIT_COMMIT "")
endif()

# PCManFM-Qt upstream base version
set(PCMANFM_QT_VERSION_MAJOR 2)
set(PCMANFM_QT_VERSION_MINOR 4)
set(PCMANFM_QT_VERSION_PATCH 1)

set(PCMANFM_QT_VERSION ${PCMANFM_QT_VERSION_MAJOR}.${PCMANFM_QT_VERSION_MINOR}.${PCMANFM_QT_VERSION_PATCH})

# Rendered man page (the template carries the fork version, not the upstream base version).
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/explorerqt.1.in" "${CMAKE_CURRENT_BINARY_DIR}/explorerqt.1" @ONLY)

# Minimum versions
set(LIBFMQT_MINIMUM_VERSION "2.4.0")
set(LXQTBT_MINIMUM_VERSION "2.4.0")
set(QT_MINIMUM_VERSION "6.6.0")


list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")

list(PREPEND CMAKE_PREFIX_PATH "${LIBFMQT_OVERLAY_PREFIX}")

find_package(Qt6DBus ${QT_MINIMUM_VERSION} REQUIRED)
find_package(Qt6LinguistTools ${QT_MINIMUM_VERSION} REQUIRED)
find_package(Qt6Widgets ${QT_MINIMUM_VERSION} REQUIRED)
find_package(Qt6Network ${QT_MINIMUM_VERSION} REQUIRED)   # the optional Windows icon download (explorerwindowsicondownload.cpp)
find_package(Qt6Svg ${QT_MINIMUM_VERSION} REQUIRED)   # explorermessagebox.cpp renders its hand-drawn severity icons
include(PrivateLibfm)
find_package(lxqt2-build-tools ${LXQTBT_MINIMUM_VERSION} REQUIRED)


message(STATUS "Building ${PROJECT_NAME} with Qt ${Qt6Core_VERSION}")

option(UPDATE_TRANSLATIONS "Update source translation translations/*.ts files" OFF)
include(GNUInstallDirs)
# The installed launcher checks the exact artifact selected for this config,
# rather than guessing a full-version filename from the runtime prefix.
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/private-libfm-runtime-$<CONFIG>.txt"
    CONTENT "$<TARGET_FILE:fm-qt6>\n")
install(FILES "${CMAKE_BINARY_DIR}/private-libfm-runtime-$<CONFIG>.txt"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/explorerqt"
    RENAME private-libfm-runtime.txt)
option(BUILD_TESTING "Build tests" ON)
option(EXPLORER_TEST_HOOKS "Compile the test hooks of the Windows icon download (never in a distributed build)" ${BUILD_TESTING})
include(CTest)
include(LXQtPreventInSourceBuilds)
include(LXQtConfigVars)
include(LXQtTranslateTs)
include(LXQtTranslateDesktop)
include(LXQtCompilerSettings NO_POLICY_SCOPE)

set(CMAKE_AUTOMOC TRUE)
set(CMAKE_AUTOUIC ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)

add_subdirectory(pcmanfm)
add_subdirectory(portal)

if(BUILD_TESTING)
    add_subdirectory(tests)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_test(NAME overlay-path-safety COMMAND ${Python3_EXECUTABLE}
        ${PROJECT_SOURCE_DIR}/tests/test_overlay_safety.py -v)
    add_test(NAME private-libfm-package-guards COMMAND ${Python3_EXECUTABLE}
        ${PROJECT_SOURCE_DIR}/tests/test_private_libfm_guards.py -v)
    add_test(NAME private-libfm-fixture-safety COMMAND ${Python3_EXECUTABLE}
        ${PROJECT_SOURCE_DIR}/tests/test_private_libfm_fixture_safety.py -v)
    add_test(NAME private-libfm-runtime-safety COMMAND ${Python3_EXECUTABLE}
        ${PROJECT_SOURCE_DIR}/tests/test_private_libfm_runtime.py -v)
    set_tests_properties(private-libfm-package-guards private-libfm-fixture-safety
        private-libfm-runtime-safety PROPERTIES
        ENVIRONMENT "L4_TEST_PREFIX=${_private_fm_prefix}")
    add_test(NAME private-libfm-embedded-paths COMMAND ${Python3_EXECUTABLE}
        ${PROJECT_SOURCE_DIR}/tests/test_embedded_paths.py -v)
    set_tests_properties(private-libfm-embedded-paths PROPERTIES TIMEOUT 120
        ENVIRONMENT "L4_TEST_PREFIX=${_private_fm_prefix}")
    add_test(NAME private-libfm-cache-selection COMMAND ${Python3_EXECUTABLE}
        ${PROJECT_SOURCE_DIR}/tests/test_private_libfm_cmake.py -v)
    set_tests_properties(private-libfm-cache-selection PROPERTIES
        ENVIRONMENT "L4_TEST_PREFIX=${_private_fm_prefix}")
    set_tests_properties(overlay-path-safety private-libfm-package-guards
        private-libfm-cache-selection PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
endif()


# add Doxygen support to generate API docs
# References:
# http://majewsky.wordpress.com/2010/08/14/tip-of-the-day-cmake-and-doxygen/
# http://www.bluequartz.net/projects/EIM_Segmentation/SoftwareDocumentation/html/usewithcmakeproject.html
option(BUILD_DOCUMENTATION "Use Doxygen to create the HTML based API documentation" OFF)
if(BUILD_DOCUMENTATION)
    find_package(Doxygen REQUIRED)
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/Doxyfile.in" "${CMAKE_CURRENT_BINARY_DIR}/Doxyfile" @ONLY)
    add_custom_target(doc ALL
        ${DOXYGEN_EXECUTABLE} "${CMAKE_CURRENT_BINARY_DIR}/Doxyfile"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
        COMMENT "Generating API documentation with Doxygen" VERBATIM
    )
    install(DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/docs" DESTINATION "${CMAKE_INSTALL_DOCDIR}")
endif()
