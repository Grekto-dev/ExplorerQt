# SPDX-License-Identifier: GPL-2.0-or-later
# Wave 47: the icon of a file follows the default application of its type (docs/fidelity/app-file-icons.md). Private XDG tree, fake applications, nothing launched.
add_executable(tst_appicons tst_appicons.cpp)
target_compile_options(tst_appicons PRIVATE -fexceptions)
set_target_properties(tst_appicons PROPERTIES AUTOUIC OFF)
target_include_directories(tst_appicons PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/common)
target_link_libraries(tst_appicons PRIVATE pcmanfm-core Qt6::Test Qt6::Network)
add_test(NAME appicons COMMAND tst_appicons)
set_tests_properties(appicons PROPERTIES TIMEOUT 300
    ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;QT_FONT_DPI=96;QT_SCALE_FACTOR=1;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
# the same test at DPR 1.5 and 2 (the pixmaps of every size are asked at the device pixel ratio too)
foreach(_dpr IN ITEMS 1.5 2)
    add_test(NAME appicons-dpr-${_dpr} COMMAND tst_appicons)
    set_tests_properties(appicons-dpr-${_dpr} PROPERTIES TIMEOUT 300
        ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr};LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
endforeach()

# The index.theme reader of the feature (w49): same answers as the first reader on tricky files and on the installed themes, and almost no malloc.
add_executable(tst_appicons_theme tst_appicons_theme.cpp)
target_compile_options(tst_appicons_theme PRIVATE -fexceptions)
set_target_properties(tst_appicons_theme PROPERTIES AUTOUIC OFF ENABLE_EXPORTS ON)   # exports: the test's own malloc counter must win over libc's
target_include_directories(tst_appicons_theme PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_appicons_theme PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME appicons-theme COMMAND tst_appicons_theme)
set_tests_properties(appicons-theme PROPERTIES TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")

# Wave 49: the "Tipo" column follows the default application of the type ("<label> (<application>)"). Same private XDG tree idea, own fixture.
add_executable(tst_apptype tst_apptype.cpp)
target_compile_options(tst_apptype PRIVATE -fexceptions)
set_target_properties(tst_apptype PROPERTIES AUTOUIC OFF)
target_include_directories(tst_apptype PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/common)
target_link_libraries(tst_apptype PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME appicons-type COMMAND tst_apptype)
set_tests_properties(appicons-type PROPERTIES TIMEOUT 300
    ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;QT_FONT_DPI=96;QT_SCALE_FACTOR=1;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
