# SPDX-License-Identifier: GPL-2.0-or-later
# Needs the Windows-icon test hooks (synthetic set): not part of a distributable (Release, -DEXPLORER_TEST_HOOKS=OFF) build.
if(EXPLORER_TEST_HOOKS)
    add_executable(tst_explorerproperties tst_explorerproperties.cpp)
    target_include_directories(tst_explorerproperties PRIVATE ${PROJECT_SOURCE_DIR}/tests/common)
    target_link_libraries(tst_explorerproperties PRIVATE pcmanfm-core Qt6::Test)
    add_test(NAME explorer-properties COMMAND tst_explorerproperties)
    set_tests_properties(explorer-properties PROPERTIES TIMEOUT 90
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FONT_DPI=96;QT_SCALE_FACTOR=1;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
    # Details tab by file type (lists measured on Windows 11; extractors on a worker thread; uses the extraction-delay test hook)
    add_executable(tst_filedetails tst_filedetails.cpp)
    target_include_directories(tst_filedetails PRIVATE "${Qt6Core_PRIVATE_INCLUDE_DIRS}")
    target_link_libraries(tst_filedetails PRIVATE pcmanfm-core Qt6::Test)
    add_test(NAME properties-filedetails COMMAND tst_filedetails)
    set_tests_properties(properties-filedetails PROPERTIES TIMEOUT 300
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FONT_DPI=96;QT_SCALE_FACTOR=1;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
endif()

# Process lifetime with Properties open: needs the real event loop and Qt's default quit-on-last-window (the QtTest suites turn it off).
add_executable(tst_props_lifetime tst_props_lifetime.cpp)
target_link_libraries(tst_props_lifetime PRIVATE pcmanfm-core Qt6::Core Qt6::Widgets)
foreach(_mode with control)
    add_test(NAME explorer-props-lifetime-${_mode} COMMAND tst_props_lifetime ${_mode})
    set_tests_properties(explorer-props-lifetime-${_mode} PROPERTIES TIMEOUT 40
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FONT_DPI=96;QT_SCALE_FACTOR=1;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
endforeach()
