# Tests of explorerqt-portal (docs/fidelity/file-dialog-portal.md): Python, own runners, private sessions only.
#   portal-optin        opt-in (--status/--enable/--disable/--forget) in file sandboxes
#   portal-system-files scripts/portal-system-files.sh and the data files of packaging/portal (--destdir / recording stub, never sudo)
#   portal-session      COMPLETE private session (dbus-daemon, xdg-desktop-portal, fake reference backend, fake dialog; Gio client + zenity)
#   portal-mutation-*   the same session with one protection switched off: the tests that guard it must fail
# The session tests need a user+mount namespace (`unshare -Urm`), PyGObject and xdg-desktop-portal; without them they end SKIPPED (77).
find_program(PORTAL_TEST_PYTHON NAMES python3 PATHS /usr/bin NO_DEFAULT_PATH)   # /usr/bin/python3 has PyGObject; the cmake/uv one may not
if(NOT PORTAL_TEST_PYTHON)
    return()
endif()
set(_t ${CMAKE_CURRENT_SOURCE_DIR})
set(_env "PORTAL_BIN=$<TARGET_FILE:explorerqt-portal>;PORTAL_BIN_NOHOOKS=$<TARGET_FILE:explorerqt-portal-nohooks>")
if(EXPLORER_TEST_HOOKS)
    add_test(NAME portal-optin COMMAND ${PORTAL_TEST_PYTHON} ${_t}/test_optin.py)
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
    set_tests_properties(portal-optin portal-system-files portal-session portal-mutation-nodelay portal-mutation-nodelegate
        portal-mutation-nolimit portal-mutation-noclosekill PROPERTIES ENVIRONMENT "${_env}" TIMEOUT 600)
    set_tests_properties(portal-session portal-mutation-nodelay portal-mutation-nodelegate portal-mutation-nolimit portal-mutation-noclosekill
        PROPERTIES SKIP_RETURN_CODE 77 RUN_SERIAL TRUE)
endif()
