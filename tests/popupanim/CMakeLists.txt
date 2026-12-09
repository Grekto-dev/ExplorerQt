# SPDX-License-Identifier: GPL-2.0-or-later
# Open/close fades of the popups (docs/fidelity/animations.md). The policy test walks the measured JSON of the Windows 11 VM (sha256 pinned);
# the widget test forces the fades on (EXPLORER_ANIMATIONS=1) and drives the animation clock by hand.
add_executable(tst_animpolicy tst_animpolicy.cpp ${PROJECT_SOURCE_DIR}/pcmanfm/exploreranimationpolicy.cpp)
target_include_directories(tst_animpolicy PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_compile_definitions(tst_animpolicy PRIVATE ANIM_FIXTURE="${CMAKE_CURRENT_SOURCE_DIR}/anim-measure.json")
target_link_libraries(tst_animpolicy PRIVATE Qt6::Core Qt6::Test)
add_test(NAME popupanim-policy COMMAND tst_animpolicy)

add_executable(tst_popupanim tst_popupanim.cpp)
target_compile_options(tst_popupanim PRIVATE -fexceptions)
target_include_directories(tst_popupanim PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_popupanim PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME popupanim-widgets COMMAND tst_popupanim)
set_tests_properties(popupanim-widgets PROPERTIES TIMEOUT 300 ENVIRONMENT
    "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;EXPLORER_ICON_SET=fluent;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
