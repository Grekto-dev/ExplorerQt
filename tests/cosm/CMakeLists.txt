# SPDX-License-Identifier: GPL-2.0-or-later
# Defeitos cosméticos da onda 17 (datas por idioma, ...). _chrome_test_env vem de tests/CMakeLists.txt.
add_executable(tst_cosmdates tst_cosmdates.cpp)
target_include_directories(tst_cosmdates PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_link_libraries(tst_cosmdates PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME cosm-dates COMMAND tst_cosmdates)
set_tests_properties(cosm-dates PROPERTIES TIMEOUT 60 ENVIRONMENT "${_chrome_test_env};QT_SCALE_FACTOR=1")
