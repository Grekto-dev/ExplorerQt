# SPDX-License-Identifier: GPL-2.0-or-later
# Wave 37: "Girar para a esquerda / direita" (docs/fidelity/image-actions.md).
#   imageactions-rotate     real files in a private folder: JPEG by EXIF orientation (all eight values), PNG/BMP pixels, refusals, atomic write
set(_ia_env "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;QT_FONT_DPI=96;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
add_executable(tst_imagerotate tst_imagerotate.cpp)
target_compile_options(tst_imagerotate PRIVATE -fexceptions)
target_include_directories(tst_imagerotate PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_imagerotate PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME imageactions-rotate COMMAND tst_imagerotate)
set_tests_properties(imageactions-rotate PROPERTIES TIMEOUT 300 ENVIRONMENT "${_ia_env}")
