# SPDX-License-Identifier: GPL-2.0-or-later
# w78: the purge of the freedesktop thumbnail cache (pcmanfm/explorerthumbcache.*). Uses the purge's test hooks (EXPLORER_TEST_HOOKS), so it is only
# added in a build that has them.
add_executable(tst_thumbcache tst_thumbcache.cpp)
set_target_properties(tst_thumbcache PROPERTIES AUTOUIC OFF)
target_link_libraries(tst_thumbcache PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME thumbcache-purge COMMAND tst_thumbcache)
set_tests_properties(thumbcache-purge PROPERTIES TIMEOUT 300
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;LC_ALL=C.UTF-8;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
