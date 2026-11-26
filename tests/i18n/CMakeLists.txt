# SPDX-License-Identifier: GPL-2.0-or-later
# Wave 8 / L6: catalogues of the app, libfm-qt and Qt in pt_BR, en and de (behavioural), and what the install puts in share/.
add_executable(tst_i18n tst_i18n.cpp)
target_compile_options(tst_i18n PRIVATE -fexceptions)
target_include_directories(tst_i18n PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_compile_definitions(tst_i18n PRIVATE
    APP_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm"
    LIBFM_QM_DIR="${EXPLORER_LIBFM_QM_DIR}"
    TS_DIR="${PROJECT_SOURCE_DIR}/pcmanfm/translations"
    SRC_DIR="${PROJECT_SOURCE_DIR}/pcmanfm"
    LUPDATE_EXE="$<TARGET_FILE:Qt6::lupdate>")
target_link_libraries(tst_i18n PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME i18n-catalogues COMMAND tst_i18n)
set_tests_properties(i18n-catalogues PROPERTIES TIMEOUT 120
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LC_ALL=C;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
add_test(NAME i18n-install-catalogues COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_install_catalogues.py
    ${CMAKE_COMMAND} ${CMAKE_BINARY_DIR} ${EXPLORER_LIBFM_QM_DIR} ${EXPLORER_QT_QM_DIR} ${PROJECT_SOURCE_DIR}/pcmanfm/translations)
set_tests_properties(i18n-install-catalogues PROPERTIES TIMEOUT 120)
