# SPDX-License-Identifier: GPL-2.0-or-later
# Wave 37: "Definir como fundo de tela" and "Girar para a esquerda / direita" (docs/fidelity/image-actions.md).
#   imageactions-rotate     real files in a private folder: JPEG by EXIF orientation (all eight values), PNG/BMP pixels, refusals, atomic write
#   imageactions-wallpaper  the exact arguments per desktop through FAKE programs (the real background is never touched)
#   imageactions-window     the real window: the buttons, tips, the run, the failure box
set(_ia_env "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;QT_FONT_DPI=96;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
foreach(_t imagerotate wallpaper)
    add_executable(tst_${_t} tst_${_t}.cpp)
    target_compile_options(tst_${_t} PRIVATE -fexceptions)
    target_include_directories(tst_${_t} PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
    target_link_libraries(tst_${_t} PRIVATE pcmanfm-core Qt6::Test)
endforeach()
add_test(NAME imageactions-rotate COMMAND tst_imagerotate)
set_tests_properties(imageactions-rotate PROPERTIES TIMEOUT 300 ENVIRONMENT "${_ia_env}")
add_test(NAME imageactions-wallpaper COMMAND tst_wallpaper)
set_tests_properties(imageactions-wallpaper PROPERTIES TIMEOUT 300 ENVIRONMENT "${_ia_env}")

add_executable(tst_imageactions tst_imageactions.cpp)
target_compile_options(tst_imageactions PRIVATE -fexceptions)
target_include_directories(tst_imageactions PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_imageactions PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME imageactions-window COMMAND tst_imageactions)
set_tests_properties(imageactions-window PROPERTIES TIMEOUT 300 ENVIRONMENT "EXPLORER_ICON_SET=fluent;QT_SCALE_FACTOR=1;${_ia_env}")
