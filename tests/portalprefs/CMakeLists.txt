# SPDX-License-Identifier: GPL-2.0-or-later
# Wave 31 / FD-9: the Preferences page "Usar este diálogo em outros aplicativos" (opt-in of the FileChooser portal backend). Everything runs with a
# private HOME/XDG and the directories of ExplorerPortalOptIn pointed at a sandbox. The textfit entries run the page in every state, light and dark,
# at DPR 1 / 1.5 / 2 and font 100 / 120 / 150 %. Mouse-driven slots run in the DPR 1 entry (the offscreen device screen is 800x600).
add_executable(tst_portalprefs tst_portalprefs.cpp)
target_compile_options(tst_portalprefs PRIVATE -fexceptions)
set_target_properties(tst_portalprefs PROPERTIES AUTOUIC OFF)
target_include_directories(tst_portalprefs PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/tests/textfit)
target_compile_definitions(tst_portalprefs PRIVATE PORTALPREFS_SOURCE_DIR="${PROJECT_SOURCE_DIR}" APP_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
target_link_libraries(tst_portalprefs PRIVATE pcmanfm-core Qt6::Test)
set(_portalprefs_env "EXPLORER_ICON_SET=fluent;QT_LOGGING_RULES=qt.qpa.*=false;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
add_test(NAME portalprefs-dpr-1 COMMAND tst_portalprefs)
set_tests_properties(portalprefs-dpr-1 PROPERTIES TIMEOUT 600 LABELS "w31-portalprefs"
    ENVIRONMENT "${_portalprefs_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr1.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=1")
foreach(_dpr IN ITEMS 1 1.5 2)
    foreach(_font IN ITEMS 1 1.2 1.5)
        add_test(NAME portalprefs-textfit-dpr${_dpr}-font${_font} COMMAND tst_portalprefs textFitMatrix aMirroredLayoutKeepsPathsAndCommandsLeftToRightAndFits)
        set_tests_properties(portalprefs-textfit-dpr${_dpr}-font${_font} PROPERTIES TIMEOUT 600 LABELS "w31-portalprefs"
            ENVIRONMENT "${_portalprefs_env};QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_BINARY_DIR}/tests/textfit/offscreen-dpr${_dpr}.json;QT_FONT_DPI=96;QT_SCALE_FACTOR=${_dpr};TEXTFIT_FONT_SCALE=${_font}")
    endforeach()
endforeach()
