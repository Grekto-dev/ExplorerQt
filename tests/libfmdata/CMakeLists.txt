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

# w45 (patches/libfm-qt/0007): Fm::Folder's pending monitor events live in hash-indexed queues (same behaviour as the old vectors, no O(n^2) in a burst)
add_executable(tst_folderevents tst_folderevents.cpp)
target_compile_options(tst_folderevents PRIVATE -fexceptions)
set_target_properties(tst_folderevents PROPERTIES AUTOUIC OFF)
target_link_libraries(tst_folderevents PRIVATE pcmanfm-core Qt6::Test Qt6::Widgets)
add_test(NAME libfm-folder-events COMMAND tst_folderevents)
set_tests_properties(libfm-folder-events PROPERTIES TIMEOUT 300
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;LC_ALL=C.UTF-8;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")

# w45 (patches/libfm-qt/0008): a same-filesystem copy reports its progress per block (8 MiB) and pauses / cancels in the middle of the file; ~800 MiB of
# temporary files (deleted at the end) inside TMPDIR
add_executable(tst_copy_progress ../transfer/tst_copy_progress.cpp)
target_compile_options(tst_copy_progress PRIVATE -fexceptions)
set_target_properties(tst_copy_progress PROPERTIES AUTOUIC OFF)
target_link_libraries(tst_copy_progress PRIVATE pcmanfm-core Qt6::Test Qt6::Widgets)
add_test(NAME libfm-copy-progress COMMAND tst_copy_progress)
set_tests_properties(libfm-copy-progress PROPERTIES TIMEOUT 300 LABELS "transfer"
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;LC_ALL=C.UTF-8;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")

# w45 (patches/libfm-qt/0010): the per-file query of Fm::FileInfoJob does not ask for access::can-trash (a mount-table parse per file on another filesystem)
add_executable(tst_fileinfojob tst_fileinfojob.cpp)
target_compile_options(tst_fileinfojob PRIVATE -fexceptions)
set_target_properties(tst_fileinfojob PROPERTIES AUTOUIC OFF)
target_link_libraries(tst_fileinfojob PRIVATE pcmanfm-core Qt6::Test Qt6::Widgets)
add_test(NAME libfm-fileinfo-job COMMAND tst_fileinfojob)
set_tests_properties(libfm-fileinfo-job PROPERTIES TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;LC_ALL=C.UTF-8;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")

# w78 (patches/libfm-qt/0011): the disk cache switch of Fm::ThumbnailJob (off = no read, no write, temporary output for a thumbnailer) and the
# failure markers in thumbnails/fail/explorerqt/ (a failed file is not retried until its mtime changes); a fake .thumbnailer counts its calls
add_executable(tst_thumbcache_libfm tst_thumbcache_libfm.cpp)
target_compile_options(tst_thumbcache_libfm PRIVATE -fexceptions)
set_target_properties(tst_thumbcache_libfm PROPERTIES AUTOUIC OFF)
target_link_libraries(tst_thumbcache_libfm PRIVATE pcmanfm-core Qt6::Test Qt6::Widgets)
add_test(NAME libfm-thumb-cache COMMAND tst_thumbcache_libfm)
set_tests_properties(libfm-thumb-cache PROPERTIES TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;LC_ALL=C.UTF-8;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")

# w78: the CPU bench of Fm::ThumbnailJob (not a test; build it with `ninja w78_thumbbench`). The same binary runs against the libfm-qt before and after patch 0011.
add_executable(w78_thumbbench EXCLUDE_FROM_ALL w78_thumbbench.cpp)
target_compile_options(w78_thumbbench PRIVATE -fexceptions)
set_target_properties(w78_thumbbench PROPERTIES AUTOUIC OFF)
target_link_libraries(w78_thumbbench PRIVATE pcmanfm-core Qt6::Widgets ${CMAKE_DL_LIBS})
