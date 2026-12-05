# Tests of explorerqt-portal (docs/fidelity/file-dialog-portal.md): Python, own runners, private sessions only.
#   portal-optin        opt-in (--status/--enable/--disable/--forget) in file sandboxes
#   portal-cli-language the command line prints ENGLISH by default (any desktop locale) and its English table equals the English catalogue
#   portal-system-files scripts/portal-system-files.sh and the data files of packaging/portal (--destdir / recording stub, never sudo)
#   portal-session      COMPLETE private session (dbus-daemon, xdg-desktop-portal, fake reference backend, fake dialog; Gio client + zenity)
#   portal-profile      the REAL backend (activated by the bus) + the REAL `explorerqt --file-dialog` child with SYNTHETIC Hayden icons: the dialog of another
#                       application uses the profile named in the opt-in record (icons, dark) and is Fluent without it (needs tests/filedialog fd_synth_icons)
#   portal-mutation-*   the same session with one protection switched off: the tests that guard it must fail
# The session tests need a user+mount namespace (`unshare -Urm`), PyGObject and xdg-desktop-portal; without them they end SKIPPED (77).
find_program(PORTAL_TEST_PYTHON NAMES python3 PATHS /usr/bin NO_DEFAULT_PATH)   # /usr/bin/python3 has PyGObject; the cmake/uv one may not
if(NOT PORTAL_TEST_PYTHON)
    return()
endif()
set(_t ${CMAKE_CURRENT_SOURCE_DIR})
set(_env "PORTAL_BIN=$<TARGET_FILE:explorerqt-portal>;PORTAL_BIN_NOHOOKS=$<TARGET_FILE:explorerqt-portal-nohooks>")
set(_env_profile "PORTAL_BUILD_DIR=${CMAKE_BINARY_DIR};EXPLORERQT_BIN=$<TARGET_FILE:explorerqt>;FD_SYNTH_BIN=${CMAKE_BINARY_DIR}/tests/filedialog/fd_synth_icons;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
if(EXPLORER_TEST_HOOKS)
    add_test(NAME portal-optin COMMAND ${PORTAL_TEST_PYTHON} ${_t}/test_optin.py)
    add_test(NAME portal-cli-language COMMAND ${PORTAL_TEST_PYTHON} ${_t}/test_cli_language.py)
    add_test(NAME portal-system-files COMMAND ${PORTAL_TEST_PYTHON} ${_t}/test_system_files.py)
    add_test(NAME portal-session COMMAND ${PORTAL_TEST_PYTHON} ${_t}/run_portal_tests.py test_session)
    add_test(NAME portal-mutation-nodelay COMMAND ${PORTAL_TEST_PYTHON} ${_t}/check_mutation.py nodelay
        test_every_kind_of_answer_waits_at_least_150_ms test_at_most_four_dialogs_at_once)
    add_test(NAME portal-mutation-nodelegate COMMAND ${PORTAL_TEST_PYTHON} ${_t}/check_mutation.py nodelegate
        test_missing_dialog_binary_delegates test_dialog_failures_each_delegate test_no_display_anywhere_delegates
        test_reference_backend_absent_too_means_cancel)
    add_test(NAME portal-mutation-nolimit COMMAND ${PORTAL_TEST_PYTHON} ${_t}/check_mutation.py nolimit test_at_most_four_dialogs_at_once)
    add_test(NAME portal-mutation-noclosekill COMMAND ${PORTAL_TEST_PYTHON} ${_t}/check_mutation.py noclosekill
        test_close_escalates_to_sigkill)
    add_test(NAME portal-mutation-nokey COMMAND ${PORTAL_TEST_PYTHON} ${_t}/check_mutation.py nokey
        test_the_app_id_of_the_client_becomes_the_remember_key test_the_key_comes_with_the_recorded_profile test_a_host_application_without_an_app_id)
    set_tests_properties(portal-mutation-nokey PROPERTIES ENVIRONMENT "${_env}" TIMEOUT 600 SKIP_RETURN_CODE 77 RUN_SERIAL TRUE)
    add_test(NAME portal-profile COMMAND ${PORTAL_TEST_PYTHON} ${_t}/run_portal_tests.py test_profile)
    add_test(NAME portal-mutation-noprofile COMMAND ${PORTAL_TEST_PYTHON} ${_t}/check_mutation.py noprofile
        test_the_recorded_profile_goes_in_front_of_file_dialog test_a_change_of_the_record_takes_effect test_save_and_folder_modes_carry_the_profile_too)
    add_test(NAME portal-mutation-noprofile-icons COMMAND ${CMAKE_COMMAND} -E env PORTAL_MUTATION_MODULE=test_profile ${PORTAL_TEST_PYTHON} ${_t}/check_mutation.py noprofile
        test_with_the_profile_in_the_record test_dark_theme_of_the_profile test_an_opt_in_made_before)
    add_test(NAME portal-mutation-nokey-widths COMMAND ${CMAKE_COMMAND} -E env PORTAL_MUTATION_MODULE=test_profile ${PORTAL_TEST_PYTHON} ${_t}/check_mutation.py nokey
        test_the_widths_of_the_client_come_back test_a_hostile_app_id_shares_the_portal_key)
    set_tests_properties(portal-mutation-nokey-widths PROPERTIES ENVIRONMENT "${_env};${_env_profile}" TIMEOUT 900 SKIP_RETURN_CODE 77 RUN_SERIAL TRUE)
    set_tests_properties(portal-profile portal-mutation-noprofile-icons PROPERTIES ENVIRONMENT "${_env};${_env_profile}")
    set_tests_properties(portal-profile portal-mutation-noprofile portal-mutation-noprofile-icons PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77 RUN_SERIAL TRUE)
    set_tests_properties(portal-mutation-noprofile PROPERTIES ENVIRONMENT "${_env}")
    set_tests_properties(portal-optin portal-cli-language portal-system-files portal-session portal-mutation-nodelay portal-mutation-nodelegate
        portal-mutation-nolimit portal-mutation-noclosekill PROPERTIES ENVIRONMENT "${_env}" TIMEOUT 600)
    set_tests_properties(portal-session portal-mutation-nodelay portal-mutation-nodelegate portal-mutation-nolimit portal-mutation-noclosekill
        PROPERTIES SKIP_RETURN_CODE 77 RUN_SERIAL TRUE)
endif()
