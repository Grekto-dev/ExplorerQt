set(pcmanfm_CORE_SRCS
    application.cpp
    mainwindow.cpp
    explorerbreadcrumb.cpp
    explorerbreadcrumb.h
    exploreraddressicon.cpp
    exploreraddressicon.h
    explorerchrome.cpp
    explorerchrome.h
    explorercontextmenu.cpp
    explorercontextmenu.h
    explorermenuconfig.cpp
    explorermenuconfig.h
    explorermenustore.cpp
    explorermenustore.h
    explorermenuengine.cpp
    explorermenuengine.h
    explorermenueditor.cpp
    explorermenueditor.h
    explorernavmenu.cpp
    explorernavmenu.h
    explorericons.cpp
    exploreranimation.cpp
    explorerstyle_nav.cpp
    explorertransient.cpp
    explorertransient.h
    explorercomputerpage.cpp
    explorercomputersource.cpp
    explorertransfercontroller.cpp
    explorertransferdialog.cpp
    explorertransferformat.cpp
    explorerspeedgraph.cpp
    explorerdialogchrome.cpp
    explorerdialogskin.cpp
    explorerframeddialog.cpp
    explorerchooser.cpp
    explorermessagebox.cpp
    explorerfileprompts.cpp
    explorersafetext.cpp
    explorerrenameprompts.cpp
    explorerneterrors.cpp
    explorerneterrors.h
    explorerconflictdialog.cpp
    tabpage.cpp
    tabbar.cpp
    statusbar.cpp
    view.cpp
    explorercontent.cpp
    explorerstyle_content.cpp
    launcher.cpp
    preferencesdialog.cpp
    explorerfolderoptions.cpp
    explorerproperties.cpp
    explorerwindowshape.cpp
    explorerdetailspane.cpp
    explorerfreespace.cpp
    xdgdir.cpp
    connectserverdialog.cpp
    settings.cpp
    bulkrename.cpp
    desktopentrydialog.cpp
)

qt6_add_dbus_adaptor(pcmanfm_DBUS_SRCS
    org.pcmanfm.Application.xml
    application.h
    PCManFM::Application
    applicationadaptor
    ApplicationAdaptor
)


# qt6_add_dbus_adaptor() already generated the moc files. It also marked the
# files with SKIP_AUTOMOC but we still need to mark them with SKIP_AUTOGEN.
# TODO: Check if this behaviour is a CMake bug.
set_source_files_properties(${pcmanfm_DBUS_SRCS} PROPERTIES SKIP_AUTOGEN ON)

set(pcmanfm_UIS
    main-win.ui
    about.ui
    shortcuts.ui
    preferences.ui
    connect.ui
    bulk-rename.ui
    desktopentrydialog.ui
)

# add translation for pcmanfm-qt
lxqt_translate_ts(QM_FILES
    UPDATE_TRANSLATIONS ${UPDATE_TRANSLATIONS}
    TEMPLATE pcmanfm-qt
    SOURCES ${pcmanfm_CORE_SRCS} ${pcmanfm_UIS}
    INSTALL_DIR "${CMAKE_INSTALL_DATADIR}/win11-explorer-qt/translations"
)

# Catalogues of the libraries whose strings the UI shows (libfm-qt: context menu "Open", "Create New", "Sorting"...; Qt: standard buttons,
# file dialog). Neither finds its own in a relocated install: libfm-qt looks in an absolute data directory it was built with, and the
# qt.conf of the portable prefix has no translations/. They are installed next to the app's own catalogues, one per language the app has, and found by
# Application::translationDirs(). Licenses: libfm-qt LGPL-2.1-or-later (the library shipped with the app), Qt translations
# "LicenseRef-Qt-Commercial OR BSD-3-Clause" (qttranslations SBOM of the SDK), so both may be redistributed.
set(EXPLORER_LIBFM_QM_DIR "${LIBFMQT_OVERLAY_PREFIX}/share/libfm-qt6/translations" CACHE INTERNAL "libfm-qt catalogues")
set(EXPLORER_QT_QM_DIR "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_TRANSLATIONS}" CACHE INTERNAL "Qt catalogues")
file(GLOB _explorer_ts "${CMAKE_CURRENT_SOURCE_DIR}/translations/pcmanfm-qt_*.ts")
foreach(_ts IN LISTS _explorer_ts)
    get_filename_component(_name "${_ts}" NAME_WE)
    string(REPLACE "pcmanfm-qt_" "" _locale "${_name}")
    foreach(_spec IN ITEMS "libfm-qt|${EXPLORER_LIBFM_QM_DIR}" "qtbase|${EXPLORER_QT_QM_DIR}")
        string(REPLACE "|" ";" _spec "${_spec}")
        list(GET _spec 0 _base)
        list(GET _spec 1 _dir)
        if(EXISTS "${_dir}/${_base}_${_locale}.qm")
            install(FILES "${_dir}/${_base}_${_locale}.qm"
                DESTINATION "${CMAKE_INSTALL_DATADIR}/win11-explorer-qt/translations")
        endif()
    endforeach()
endforeach()

add_library(pcmanfm-core STATIC
    ${pcmanfm_CORE_SRCS}
    ${pcmanfm_DBUS_SRCS}
    ${pcmanfm_UIS}
    ${QM_FILES}
)

file(GLOB_RECURSE EXPLORER_ICON_FILES CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/icons/explorer/*")
qt6_add_resources(pcmanfm-core explorer_icons
    PREFIX "/icons/win11-explorer-qt"
    BASE "${PROJECT_SOURCE_DIR}/icons/explorer"
    FILES ${EXPLORER_ICON_FILES})
# Address-bar root silhouettes (clean-room d7: icons/clean/svg/addressbar-*.svg, `currentColor`), embedded in EVERY build, also
# Fluent-only, as `address_glyphs` (:/address-glyphs/addressbar-<kind>.svg); drawn by exploreraddressicon.cpp.
set(EXPLORER_ADDRESS_GLYPHS addressbar-home.svg addressbar-gallery.svg addressbar-computer.svg addressbar-network.svg)
list(TRANSFORM EXPLORER_ADDRESS_GLYPHS PREPEND "${PROJECT_SOURCE_DIR}/icons/clean/svg/" OUTPUT_VARIABLE EXPLORER_ADDRESS_GLYPH_FILES)
qt6_add_resources(pcmanfm-core address_glyphs
    PREFIX "/address-glyphs"
    BASE "${PROJECT_SOURCE_DIR}/icons/clean/svg"
    FILES ${EXPLORER_ADDRESS_GLYPH_FILES})
# Fluent UI System Icons (MIT): themes generated from icons/fluent by scripts/build_fluent_theme.py, embedded as
# `fluent_icons` (prefix /icons -> :/icons/win11-fluent[-dark]/..., :/icons/names.json).
include("${PROJECT_SOURCE_DIR}/icons/fluent/FluentTheme.cmake")
explorer_generate_fluent_theme("${CMAKE_BINARY_DIR}/fluent-theme" EXPLORER_FLUENT_FILES)
qt6_add_resources(pcmanfm-core fluent_icons
    PREFIX "/icons"
    BASE "${CMAKE_BINARY_DIR}/fluent-theme"
    FILES ${EXPLORER_FLUENT_FILES})
# EXPLORER_ICON_THEME=clean (default on this branch) compiles the hand-drawn clean-room themes generated from icons/clean by
# tools/icons/build_clean_theme.py INTO THE SAME BINARY as Fluent, embedded as `clean_icons`
# (:/icons/win11-clean[-dark]/..., :/icons/clean-names.json). The set in use is chosen at run time (Appearance/IconSet,
# EXPLORER_ICON_SET). They inherit win11-fluent[-dark], so names that are not redrawn fall back to Fluent. With
# EXPLORER_ICON_THEME=fluent the clean resource is not embedded and nothing else changes.
if(EXPLORER_ICON_THEME STREQUAL "clean")
    include("${PROJECT_SOURCE_DIR}/icons/clean/CleanTheme.cmake")
    explorer_generate_clean_theme("${CMAKE_BINARY_DIR}/clean-theme" EXPLORER_CLEAN_FILES)
    qt6_add_resources(pcmanfm-core clean_icons
        PREFIX "/icons"
        BASE "${CMAKE_BINARY_DIR}/clean-theme"
        FILES ${EXPLORER_CLEAN_FILES})
    set_source_files_properties(explorericons.cpp PROPERTIES COMPILE_DEFINITIONS EXPLORER_ICON_THEME_CLEAN=1)
    message(STATUS "Icon sets compiled in: Fluent + clean (run time: Appearance/IconSet, EXPLORER_ICON_SET)")
else()
    message(STATUS "Icon sets compiled in: Fluent only")
endif()
# Selawik (SIL OFL 1.1, microsoft/Selawik 1.01): the three unmodified TTFs, embedded as `selawik_fonts`
# (:/fonts/selawik/*.ttf). Verified against fonts/selawik/manifest.json by scripts/fetch_selawik.py --check.
qt6_add_resources(pcmanfm-core selawik_fonts
    PREFIX "/fonts/selawik"
    BASE "${PROJECT_SOURCE_DIR}/fonts/selawik"
    FILES "${PROJECT_SOURCE_DIR}/fonts/selawik/selawk.ttf"
          "${PROJECT_SOURCE_DIR}/fonts/selawik/selawkb.ttf"
          "${PROJECT_SOURCE_DIR}/fonts/selawik/selawksb.ttf")
install(FILES "${PROJECT_SOURCE_DIR}/icons/explorer/scalable/places/folder.svg"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps"
    RENAME win11-explorer-qt.svg)

target_include_directories(pcmanfm-core PUBLIC
    ${CMAKE_CURRENT_BINARY_DIR}
    ${CMAKE_CURRENT_BINARY_DIR}/pcmanfm-core_autogen/include
    ${CMAKE_CURRENT_SOURCE_DIR}
    "${LIBFMQT_SOURCE_DIR}"
    "${LIBFMQT_INCLUDE_DIR}"
)
if(NOT EXISTS "${LIBFMQT_SOURCE_DIR}/core/filetransferjob.h" OR NOT EXISTS "${LIBFMQT_INCLUDE_DIR}/fm-qt6_export.h")
    message(FATAL_ERROR "LIBFMQT_SOURCE_DIR and LIBFMQT_INCLUDE_DIR must point to the matching libfm-qt overlay")
endif()
target_compile_definitions(pcmanfm-core
    PRIVATE
        PCMANFM_DATA_DIR="${CMAKE_INSTALL_PREFIX}/share/win11-explorer-qt"
        GREKTO_EXPLORER_VERSION="${GREKTO_EXPLORER_VERSION}"
        PCMANFM_QT_VERSION="${PCMANFM_QT_VERSION}"
        LIBFM_DATA_DIR="${PKG_FM_PREFIX}/share/libfm"
)

target_include_directories(pcmanfm-core
    PRIVATE
        "${Qt6Gui_PRIVATE_INCLUDE_DIRS}"
)

target_link_libraries(pcmanfm-core PUBLIC
    Qt6::Widgets
    Qt6::Svg
    Qt6::DBus
    fm-qt6
)

add_executable(win11-explorer-qt pcmanfm.cpp)
target_link_libraries(win11-explorer-qt PRIVATE pcmanfm-core)
set_target_properties(win11-explorer-qt PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
install(TARGETS win11-explorer-qt RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

install(FILES "${PROJECT_SOURCE_DIR}/packaging/win11-explorer-qt.desktop"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")

# prevent the generated files from being deleted during make clean
set_directory_properties(PROPERTIES CLEAN_NO_CUSTOM true)
