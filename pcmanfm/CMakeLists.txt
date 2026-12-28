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
    explorerzip.cpp
    explorerzip.h
    explorercontextmenu.h
    explorerfileactions.cpp
    explorerfileactions.h
    explorermenurules.cpp
    explorermenurules.h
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
    explorericonframe.cpp
    explorerfileicon.cpp
    explorerappicons.cpp
    explorerappicons.h
    explorericontheme.cpp
    explorericontheme.h
    explorerwindowsicons.cpp
    explorerwindowsicons.h
    explorerwindowsicondownload.cpp
    explorerwindowsicondownload.h
    exploreranimation.cpp
    exploreranimationpolicy.cpp
    explorerpopupmotion.cpp
    explorerpopupwindow.cpp
    explorerstyle_nav.cpp
    explorertransient.cpp
    explorertransient.h
    explorercomputerpage.cpp
    explorercomputermenu.cpp
    explorertypeahead.cpp
    explorertypeahead.h
    explorerhomehost.cpp
    explorerhomepage.cpp
    explorerhomesource.cpp
    explorerhomestore.cpp
    exploreraboutdialog.cpp
    exploreraboutdialog.h
    explorerorigindata.h
    explorerappicon.cpp
    explorerappicon.h
    explorerlegacymigration.cpp
    explorerlegacymigration.h
    explorerdefaultfm.cpp
    explorerdefaultfm.h
    explorerdefaultfmbox.cpp
    explorerdefaultfmbox.h
    explorerfilemanager1.cpp
    explorerfilemanager1.h
    explorerportaloptin.cpp
    explorerportaloptin.h
    explorerportalelevate.cpp
    explorerportalelevate.h
    explorerportalpage.cpp
    explorerportalpage.h
    explorercomputersource.cpp
    explorervolumeactions.cpp
    explorerbounded.cpp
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
    explorerundo.cpp
    explorersafetext.cpp
    explorerdragdrop.cpp
    explorerdragdrop.h
    explorerdragrelease.cpp
    explorerdragrelease.h
    explorerrenameprompts.cpp
    explorernewmenu.cpp
    explorernewmenu.h
    explorerneterrors.cpp
    explorerneterrors.h
    explorerconflictdialog.cpp
    explorerfdcore.cpp
    explorerfdcore.h
    explorerfdmemory.cpp
    explorerfdmemory.h
    explorerfiledialog.cpp
    explorerfiledialog.h
    explorerfdparts.cpp
    explorerfdparts.h
    explorerthumbcache.cpp
    explorerthumbcache.h
    explorerfdthumbs.cpp
    explorerfdthumbs.h
    explorerfdfooter.cpp
    explorerfdfooter.h
    explorerfdcli.cpp
    explorerfdcli.h
    tabpage.cpp
    tabbar.cpp
    statusbar.cpp
    view.cpp
    explorerbadges.cpp
    explorerbadges.h
    explorercontent.cpp
    explorerfoldersize.cpp
    explorerfoldersize.h
    explorersearch.cpp
    explorersearch.h
    explorersearchmodel.cpp
    explorersearchmodel.h
    explorerstyle_content.cpp
    launcher.cpp
    preferencesdialog.cpp
    explorerfolderoptions.cpp
    explorerfolderviews.cpp
    explorerresetdefaults.cpp
    explorerresetdefaults.h
    explorerhoverselect.cpp
    explorerhoverselect.h
    explorerscroll.cpp
    explorerscroll.h
    explorerscrollchoice.h
    explorerzoom.cpp
    explorerzoom.h
    explorerhomefilter.cpp
    explorercolumnfilter.cpp
    explorercommandbarmodel.cpp
    explorerimageactions.cpp
    explorerimageactions.h
    explorerimagerotate.cpp
    explorerimagerotate.h
    explorerwallpaper.cpp
    explorerwallpaper.h
    explorerejecttarget.cpp
    explorerlanguage.cpp
    explorerlibraries.cpp
    explorerlibrariespage.cpp
    explorerlibraryrename.cpp
    explorera11yguard.cpp
    explorerquickaccess.cpp
    explorertheme.cpp
    explorerproperties.cpp
    explorerattrjob.cpp
    explorerattrdialog.cpp
    explorerwindowshape.cpp
    explorerdetailspane.cpp
    explorerfiledetails.cpp
    explorerfiledetails.h
    explorerdatetime.cpp
    explorerasyncsave.cpp
    explorerasyncsave.h
    explorermemtrim.cpp
    explorermemtrim.h
    explorerterminal.cpp
    explorerterminal.h
    explorerdatetime.h
    explorerfreespace.cpp
    explorertrashorigins.cpp
    explorertrashorigins.h
    explorermenudot.cpp
    explorermenudot.h
    explorerlivewatch.cpp
    explorerlivewatch.h
    startupguard.cpp
    startupguard.h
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
    INSTALL_DIR "${CMAKE_INSTALL_DATADIR}/explorerqt/translations"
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
                DESTINATION "${CMAKE_INSTALL_DATADIR}/explorerqt/translations")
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
    PREFIX "/icons/explorerqt"
    BASE "${PROJECT_SOURCE_DIR}/icons/explorer"
    FILES ${EXPLORER_ICON_FILES})
# Address-bar root silhouettes (hand-drawn: icons/clean/svg/addressbar-*.svg, `currentColor`), embedded as `address_glyphs`
# (:/address-glyphs/addressbar-<kind>.svg); drawn by exploreraddressicon.cpp only while the Windows icon theme is in use.
set(EXPLORER_ADDRESS_GLYPHS addressbar-home.svg addressbar-gallery.svg addressbar-computer.svg addressbar-network.svg)
list(TRANSFORM EXPLORER_ADDRESS_GLYPHS PREPEND "${PROJECT_SOURCE_DIR}/icons/clean/svg/" OUTPUT_VARIABLE EXPLORER_ADDRESS_GLYPH_FILES)
qt6_add_resources(pcmanfm-core address_glyphs
    PREFIX "/address-glyphs"
    BASE "${PROJECT_SOURCE_DIR}/icons/clean/svg"
    FILES ${EXPLORER_ADDRESS_GLYPH_FILES})
# The optional "Windows" icon theme: ONLY a table (file name -> sha256) of the ~40 files the app may download after the user's
# confirmation. No Windows icon is embedded; tests/icons/test_windows_icons.py fails if one is tracked.
qt6_add_resources(pcmanfm-core windows_icons_manifest
    PREFIX "/data"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/data"
    FILES "${CMAKE_CURRENT_SOURCE_DIR}/data/windows-icons-manifest.json")
# The test hooks of the Windows icon download (loopback server, own manifest; hashes still verified) exist ONLY with -DEXPLORER_TEST_HOOKS=ON.
if(EXPLORER_TEST_HOOKS)
    target_compile_definitions(pcmanfm-core PUBLIC EXPLORER_TEST_HOOKS=1)
endif()
# Fluent UI System Icons (MIT): themes generated from icons/fluent by scripts/build_fluent_theme.py, embedded as
# `fluent_icons` (prefix /icons -> :/icons/win11-fluent[-dark]/..., :/icons/names.json).
include("${PROJECT_SOURCE_DIR}/icons/fluent/FluentTheme.cmake")
explorer_generate_fluent_theme("${CMAKE_BINARY_DIR}/fluent-theme" EXPLORER_FLUENT_FILES)
qt6_add_resources(pcmanfm-core fluent_icons
    PREFIX "/icons"
    BASE "${CMAKE_BINARY_DIR}/fluent-theme"
    FILES ${EXPLORER_FLUENT_FILES})
# The project's own redrawn icons (icons/clean, hand-drawn, clean room; layer 2 of the Windows theme): themes win11-redrawn[-dark] generated at
# configure time by tools/icons/build_clean_theme.py, ALWAYS compiled in as `redrawn_icons` (:/icons/win11-redrawn[-dark]/...,
# :/icons/redrawn-names.json, :/icons/redrawn-aliases.json). They inherit win11-windows (downloaded) and win11-fluent[-dark]. Nothing in them is used
# while the Fluent theme is selected; with the Windows theme a role gets this art first, then the downloaded icon, then Fluent (icon-themes.md).
include("${PROJECT_SOURCE_DIR}/icons/clean/CleanTheme.cmake")
explorer_generate_clean_theme("${CMAKE_BINARY_DIR}/redrawn-theme" EXPLORER_REDRAWN_FILES)
qt6_add_resources(pcmanfm-core redrawn_icons
    PREFIX "/icons"
    BASE "${CMAKE_BINARY_DIR}/redrawn-theme"
    FILES ${EXPLORER_REDRAWN_FILES})
# Selawik (SIL OFL 1.1, microsoft/Selawik 1.01): the three unmodified TTFs, embedded as `selawik_fonts`
# (:/fonts/selawik/*.ttf). Verified against fonts/selawik/manifest.json by scripts/fetch_selawik.py --check.
qt6_add_resources(pcmanfm-core selawik_fonts
    PREFIX "/fonts/selawik"
    BASE "${PROJECT_SOURCE_DIR}/fonts/selawik"
    FILES "${PROJECT_SOURCE_DIR}/fonts/selawik/selawk.ttf"
          "${PROJECT_SOURCE_DIR}/fonts/selawik/selawkb.ttf"
          "${PROJECT_SOURCE_DIR}/fonts/selawik/selawksb.ttf")
# The icon of the application (a folder whose blue handle is a penguin's face): packaging/icons/explorerqt.svg, the owner's file byte for byte,
# is what the packages install for the menu / launcher / taskbar. QtSvg skips its clip path, so the program compiles in
# packaging/icons/qt/explorerqt.svg as :/appicon/explorerqt.svg (window icon, About, file dialog; explorerappicon.cpp): the same drawing with
# the clip flattened into plain shapes, written by tools/icons/derive_app_icon_qt.py (CTest app-icon-derived checks it is up to date).
qt6_add_resources(pcmanfm-core app_icon
    PREFIX "/appicon"
    BASE "${PROJECT_SOURCE_DIR}/packaging/icons/qt"
    FILES "${PROJECT_SOURCE_DIR}/packaging/icons/qt/explorerqt.svg")
install(FILES "${PROJECT_SOURCE_DIR}/packaging/icons/explorerqt.svg"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps")

set_source_files_properties(exploreraboutdialog.cpp PROPERTIES COMPILE_DEFINITIONS "EXPLORERQT_GIT_COMMIT=\"${EXPLORERQT_GIT_COMMIT}\"")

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
        PCMANFM_DATA_DIR="${CMAKE_INSTALL_PREFIX}/share/explorerqt"
        EXPLORERQT_VERSION="${EXPLORERQT_VERSION}"
        PCMANFM_QT_VERSION="${PCMANFM_QT_VERSION}"
        LIBFM_DATA_DIR="${PKG_FM_PREFIX}/share/libfm"
)

target_include_directories(pcmanfm-core
    PRIVATE
        "${Qt6Gui_PRIVATE_INCLUDE_DIRS}"
        "${Qt6Core_PRIVATE_INCLUDE_DIRS}"   # QZipReader (explorersearch.cpp: the text of .docx/.odt/.epub...)
)

target_link_libraries(pcmanfm-core PUBLIC
    Qt6::Widgets
    Qt6::Svg
    Qt6::DBus
    Qt6::Network
    fm-qt6
)

add_executable(explorerqt pcmanfm.cpp)
target_link_libraries(explorerqt PRIVATE pcmanfm-core)
set_target_properties(explorerqt PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
install(TARGETS explorerqt RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

install(FILES "${PROJECT_SOURCE_DIR}/packaging/explorerqt.desktop"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")

# prevent the generated files from being deleted during make clean
set_directory_properties(PROPERTIES CLEAN_NO_CUSTOM true)
