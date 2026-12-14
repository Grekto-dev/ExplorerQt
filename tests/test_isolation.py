# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
"""Source/build-plan contracts for the fork's safety boundary."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]


def text(path):
    return (ROOT / path).read_text(encoding="utf-8")


class IsolationContracts(unittest.TestCase):
    def test_fork_executable_and_bus_identity_are_distinct(self):
        root = text("CMakeLists.txt")
        app_cmake = text("pcmanfm/CMakeLists.txt")
        app = text("pcmanfm/application.cpp")
        self.assertRegex(root, r"project\(explorerqt")
        self.assertRegex(app_cmake, r"add_executable\(explorerqt")
        self.assertIn('"org.grekto.ExplorerQt"', app)
        self.assertIn('"explorerqt"', app)
        self.assertNotIn('"org.pcmanfm.PCManFM"', app)

    def test_filemanager1_is_only_asked_for_while_explorerqt_is_the_default_and_never_queued(self):
        # docs/fidelity/show-items.md: the name lives in one module, is asked for only when GIO says ExplorerQt is the default for
        # folders, with REPLACE_EXISTING|DO_NOT_QUEUE (ReplaceExistingService) and ALLOW_REPLACEMENT; never queued, never activated.
        app = text("pcmanfm/application.cpp")
        module = text("pcmanfm/explorerfilemanager1.cpp")
        self.assertNotIn("org.freedesktop.FileManager1", app)
        self.assertNotIn("QueueService", app)
        self.assertNotIn("QueueService", module.replace("ReplaceExistingService", ""))
        self.assertIn("QDBusConnectionInterface::ReplaceExistingService", module)
        self.assertIn("QDBusConnectionInterface::AllowReplacement", module)
        self.assertIn("if(!isDefault) {\n        return Claim::NotDefault;", module)
        self.assertIn('g_app_info_get_default_for_type("inode/directory"', module)
        self.assertIn("QDBusConnection::ExportScriptableSlots", module)
        self.assertNotIn("ApplicationAdaptorFreeDesktopFileManager", app)
        self.assertNotIn("applicationadaptorfreedesktopfilemanager", text("pcmanfm/CMakeLists.txt"))
        for path in ROOT.joinpath("packaging").rglob("*"):
            if path.is_file() and path.suffix in (".service", ".in", ".desktop", ".sh"):
                self.assertNotIn("org.freedesktop.FileManager1", path.read_text(errors="replace"), str(path))

    def test_desktop_and_wallpaper_cli_operations_are_rejected(self):
        app = text("pcmanfm/application.cpp")
        for option in ("desktop", "desktop-off", "desktop-pref", "set-wallpaper", "wallpaper-mode", "daemon-mode"):
            self.assertIn(f'QStringLiteral("{option}")', app)
        self.assertIn("Unsupported option", app)
        self.assertIn("std::exit(EXIT_FAILURE)", app)

    def test_desktop_dbus_operations_cannot_take_over_desktop(self):
        app = text("pcmanfm/application.cpp")
        xml = text("pcmanfm/org.pcmanfm.Application.xml")
        self.assertNotRegex(xml, r'<method name="(?:desktopManager|desktopPrefrences|setWallpaper)"')
        self.assertIn("void Application::desktopManager(bool", app)
        desktop_manager = app[app.index("void Application::desktopManager(bool"):app.index("void Application::desktopPrefrences")]
        self.assertIn("enableDesktopManager_ = false", desktop_manager)

    def test_runtime_volume_automation_is_disabled(self):
        app = text("pcmanfm/application.cpp")
        settings = text("pcmanfm/settings.cpp")
        self.assertNotIn("QTimer::singleShot(3000, this, &Application::initVolumeManager)", app)
        self.assertNotIn('g_signal_connect(volumeMonitor_, "volume-added"', app)
        # w39: the empty stubs of the old volume manager / desktop window chain are gone (nothing called them: nm of the binary had them only
        # because the Q_SLOT table and the class listed them), so a volume monitor cannot come back through a forgotten slot
        header = text("pcmanfm/application.h")
        for name in ("initVolumeManager", "onVolumeAdded", "autoMountVolume", "createDesktopWindow", "volumeMonitor_"):
            self.assertNotIn(name, app, name)
            self.assertNotIn(name, header, name)
        self.assertRegex(settings, r"mountOnStartup_\(false\)")
        self.assertRegex(settings, r"mountRemovable_\(false\)")
        self.assertRegex(settings, r"autoRun_\(false\)")

    def test_no_layershell_and_only_fork_packaging_is_installed(self):
        root = text("CMakeLists.txt")
        app_cmake = text("pcmanfm/CMakeLists.txt")
        self.assertNotIn("LayerShellQt", root + app_cmake)
        self.assertIn("pcmanfm-core", app_cmake)
        self.assertIn("explorerchrome.cpp", app_cmake)
        # The legacy man page may be rendered (version string) but must never be installed.
        self.assertIsNone(re.search(r"install\s*\([^)]*pcmanfm-qt\.1", root, re.S))
        self.assertIn("packaging/explorerqt.desktop", app_cmake)
        self.assertNotIn("${DESKTOP_FILES}", app_cmake)

    def test_config_and_translation_paths_are_fork_scoped(self):
        app = text("pcmanfm/application.cpp")
        app_cmake = text("pcmanfm/CMakeLists.txt")
        settings = text("pcmanfm/settings.cpp")
        self.assertIn("explorerqt", app)
        self.assertIn("explorerqt", settings)
        self.assertIn("PCMANFM_DATA_DIR", app_cmake)
        self.assertIn("pcmanfm-qt_", app)
        self.assertIn("translations/pcmanfm-qt_pt_BR.ts", "\n".join(p.as_posix() for p in (ROOT / "pcmanfm/translations").glob("*.ts")))

    def test_profile_names_cannot_traverse(self):
        app = text("pcmanfm/application.cpp")
        settings = text("pcmanfm/settings.cpp")
        self.assertIn("safeProfile.match(profileName_)", app)
        self.assertIn("safeProfile.match(profile)", settings)
        self.assertIn("..", app)

    def test_reusable_core_and_ctest_are_configured(self):
        root = text("CMakeLists.txt")
        app_cmake = text("pcmanfm/CMakeLists.txt")
        self.assertIn("include(CTest)", root)
        self.assertRegex(root, r"option\(BUILD_TESTING")
        self.assertRegex(app_cmake, r"add_library\(pcmanfm-core STATIC")
        self.assertNotRegex(app_cmake, r"pcmanfm-core\s*\([^)]*pcmanfm\.cpp")
        self.assertIn("AUTOUIC", root)


if __name__ == "__main__":
    unittest.main()
