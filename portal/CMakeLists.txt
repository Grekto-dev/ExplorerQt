# explorerqt-portal: the xdg-desktop-portal FileChooser backend + opt-in command line (docs/fidelity/file-dialog-portal.md).
# QtCore + QtDBus only (no widgets, no libfm-qt): it must start in a few ms and run where no display exists.
set(CMAKE_AUTOMOC ON)
set(_portal_sources
    main.cpp
    portalservice.cpp
    portalservice.h
    portalconvert.cpp
    portalconvert.h
    ${PROJECT_SOURCE_DIR}/pcmanfm/explorerportaloptin.cpp
    ${PROJECT_SOURCE_DIR}/pcmanfm/explorerportaloptin.h)

add_executable(explorerqt-portal ${_portal_sources})
target_link_libraries(explorerqt-portal PRIVATE Qt6::Core Qt6::DBus)
target_compile_definitions(explorerqt-portal PRIVATE EXPLORERQT_VERSION="${EXPLORERQT_VERSION}")
target_include_directories(explorerqt-portal PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
if(EXPLORER_TEST_HOOKS)
    # Environment switches (fake dialog, mutations, short timeouts) exist ONLY here; a release configuration compiles none of them.
    target_compile_definitions(explorerqt-portal PRIVATE EXPLORER_TEST_HOOKS=1)
endif()
set_target_properties(explorerqt-portal PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
# next to the app: <prefix>/libexec/explorerqt-portal in the package (scripts/portable_prefix.py puts it there); plain `install` uses libexec/
install(TARGETS explorerqt-portal RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR})
install(FILES "${PROJECT_SOURCE_DIR}/packaging/portal/explorerqt.portal"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/explorerqt/portal")

if(BUILD_TESTING)
    # The same sources WITHOUT the hooks: the tests prove it ignores every EXPLORERQT_PORTAL_* switch (a distributed binary is this one).
    add_executable(explorerqt-portal-nohooks EXCLUDE_FROM_ALL ${_portal_sources})
    target_link_libraries(explorerqt-portal-nohooks PRIVATE Qt6::Core Qt6::DBus)
    target_compile_definitions(explorerqt-portal-nohooks PRIVATE EXPLORERQT_VERSION="${EXPLORERQT_VERSION}")
    target_include_directories(explorerqt-portal-nohooks PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    set_target_properties(explorerqt-portal-nohooks PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    add_subdirectory(tests)
endif()
