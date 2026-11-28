# SPDX-License-Identifier: GPL-2.0-or-later
# Integration of the wave-17 lots (hover infotip x cosm date format). _chrome_test_env comes from tests/CMakeLists.txt.
add_executable(tst_w17int tst_w17int.cpp)
target_include_directories(tst_w17int PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_w17int PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME w17int COMMAND tst_w17int)
set_tests_properties(w17int PROPERTIES TIMEOUT 60 ENVIRONMENT "${_chrome_test_env};QT_SCALE_FACTOR=1")
