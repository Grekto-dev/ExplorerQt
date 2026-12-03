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

# Wave 29: the interface language (English default, [UI] Language / EXPLORERQT_LANG, combo of Preferences, RTL, restart) and the tool that applies the
# translators' JSON to the .ts files. These tests set EXPLORERQT_LANG themselves (the harness-wide EXPLORERQT_LANG=system of tests/CMakeLists.txt skips them).
add_executable(tst_language tst_language.cpp)
target_compile_options(tst_language PRIVATE -fexceptions)
target_include_directories(tst_language PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
target_compile_definitions(tst_language PRIVATE DOC_PATH="${PROJECT_SOURCE_DIR}/docs/i18n-translations.md" APP_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm" LIBFM_QM_DIR="${EXPLORER_LIBFM_QM_DIR}"
    TS_DIR="${PROJECT_SOURCE_DIR}/pcmanfm/translations" LRELEASE_EXE="$<TARGET_FILE:Qt6::lrelease>")
target_link_libraries(tst_language PRIVATE pcmanfm-core Qt6::Test)
add_test(NAME i18n-language COMMAND tst_language)
set_tests_properties(i18n-language PROPERTIES TIMEOUT 300 LABELS "w29-language"
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LC_ALL=C;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
add_test(NAME i18n-apply-tool COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_apply_translations.py ${PROJECT_SOURCE_DIR}/tools/i18n/apply_translations.py)
set_tests_properties(i18n-apply-tool PROPERTIES TIMEOUT 120 LABELS "w29-language")
add_test(NAME i18n-translations-complete COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_translations_complete.py
    $<TARGET_FILE:Qt6::lrelease> ${PROJECT_SOURCE_DIR}/docs/i18n-translations.md ${PROJECT_SOURCE_DIR}/pcmanfm/translations)
set_tests_properties(i18n-translations-complete PROPERTIES TIMEOUT 300 LABELS "w29-language" SKIP_REGULAR_EXPRESSION "SKIPPED: docs/i18n-translations.md says status: partial")

# Phase 8 / w41: the interface does not call the user's system "Windows" nor cite Microsoft products as part of it (docs/fidelity/brand-text.md).
# Source (lupdate) + every catalogue; the few names that must stay are in an explicit, commented allow-list inside the test.
add_test(NAME brand-text COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_brand_text.py
    $<TARGET_FILE:Qt6::lupdate> ${PROJECT_SOURCE_DIR}/pcmanfm ${PROJECT_SOURCE_DIR}/pcmanfm/translations)
set_tests_properties(brand-text PROPERTIES TIMEOUT 300 LABELS "w41-brand")
