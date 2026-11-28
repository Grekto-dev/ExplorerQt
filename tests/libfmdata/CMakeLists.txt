# SPDX-License-Identifier: GPL-2.0-or-later
# w20: the private libfm-qt6 must read its OWN data files (terminals.list, archivers.list, translations) from <its lib dir>/../share/libfm-qt6
# (patches/libfm-qt/0005), not from the build prefix baked into the binary: a copy at another path must use ITS data.
add_executable(tst_libfmdata tst_libfmdata.cpp)
target_compile_options(tst_libfmdata PRIVATE -fexceptions)
target_compile_definitions(tst_libfmdata PRIVATE LIBFM_OVERLAY_PREFIX="${_private_fm_prefix}")
target_link_libraries(tst_libfmdata PRIVATE pcmanfm-core Qt6::Test ${CMAKE_DL_LIBS})
add_test(NAME libfm-data-dir COMMAND tst_libfmdata)
set_tests_properties(libfm-data-dir PROPERTIES TIMEOUT 60
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
