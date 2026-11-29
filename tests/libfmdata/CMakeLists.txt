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

# w28 (B1, patches/libfm-qt/0006): the hash index of FolderModel::findItemByFileInfo answers what the linear scan answered (100 000 random mutations)
add_executable(tst_foldermodelindex tst_foldermodelindex.cpp)
target_compile_options(tst_foldermodelindex PRIVATE -fexceptions)
set_target_properties(tst_foldermodelindex PROPERTIES AUTOUIC OFF)
target_link_libraries(tst_foldermodelindex PRIVATE pcmanfm-core Qt6::Test Qt6::Widgets)
add_test(NAME libfm-foldermodel-index COMMAND tst_foldermodelindex)
set_tests_properties(libfm-foldermodel-index PROPERTIES TIMEOUT 300
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
