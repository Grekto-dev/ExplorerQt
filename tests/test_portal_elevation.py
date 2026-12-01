#!/usr/bin/env python3
"""The polkit elevation of the Preferences page (pcmanfm/explorerportalelevate.*, explorerportalpage.cpp) stays small and fixed.

What a unit test with a stand-in for pkexec cannot show: that a RELEASE build (no EXPLORER_TEST_HOOKS) has no way to swap the program that is
elevated, that nothing reads the environment, and that the root script only names the system programs and the two fixed destinations.

SPDX-License-Identifier: GPL-2.0-or-later
"""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
ELEVATE = (ROOT / "pcmanfm/explorerportalelevate.cpp").read_text()
HEADER = (ROOT / "pcmanfm/explorerportalelevate.h").read_text()
PAGE = (ROOT / "pcmanfm/explorerportalpage.cpp").read_text()
PAGE_H = (ROOT / "pcmanfm/explorerportalpage.h").read_text()


def script() -> str:
    m = re.search(r"const char kInstallScript\[\] =\n(.*?);\n", ELEVATE, re.S)
    assert m, "kInstallScript not found"
    parts = re.findall(r'"((?:[^"\\]|\\.)*)"', m.group(1))
    return "".join(p.encode().decode("unicode_escape") for p in parts)


def unquoted_arguments(text: str) -> list:
    """Positions of $1/$2/$3 that sit outside double quotes (single-quoted spans are literal text)."""
    out, dq, sq, i = [], False, False, 0
    while i < len(text):
        c = text[i]
        if c == "\\" and not sq:
            i += 2
            continue
        if c == "'" and not dq:
            sq = not sq
        elif c == '"' and not sq:
            dq = not dq
        elif c == "$" and not sq and not dq and text[i + 1:i + 2] in ("1", "2", "3"):
            out.append(i)
        i += 1
    return out


class Elevation(unittest.TestCase):
    def test_nothing_reads_the_environment(self):
        for name, text in (("elevate.cpp", ELEVATE), ("elevate.h", HEADER), ("page.cpp", PAGE)):
            self.assertIsNone(re.search(r"qgetenv|qEnvironmentVariable|getenv|qputenv|QProcessEnvironment|systemEnvironment", text), name)

    def test_the_programs_are_three_system_paths(self):
        self.assertIn('kPkexec = "/usr/bin/pkexec"', HEADER)
        self.assertIn('kSh = "/usr/bin/sh"', HEADER)
        self.assertIn('kRm = "/usr/bin/rm"', HEADER)
        self.assertIn('kPortalDest = "/usr/share/xdg-desktop-portal/portals/explorerqt.portal"', HEADER)
        self.assertIn('kServiceDest = "/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service"', HEADER)

    def test_the_elevator_can_only_change_inside_the_test_hooks_block(self):
        # every use of the injected value sits between `#ifdef EXPLORER_TEST_HOOKS` and `#endif`; the fallback is the constant
        m = re.search(r"QString ExplorerPortalPage::elevatorProgram\(\) const \{\n(.*?)\n\}\n", PAGE, re.S)
        self.assertTrue(m)
        body = m.group(1)
        self.assertRegex(body, r"#ifdef EXPLORER_TEST_HOOKS\n.*\.elevator.*\n.*\n#endif\n\s*return QString::fromLatin1\(ExplorerPortalElevate::kPkexec\);")
        self.assertEqual(len(re.findall(r"\.elevator\b", PAGE)), 1, "the injected elevator is read in exactly one place")
        self.assertEqual(len(re.findall(r"startInstall\(|startRemove\(", PAGE)), 2)
        for call in re.findall(r"job_->start(?:Install|Remove)\((elevatorProgram\(\)|[^,)]*)", PAGE):
            self.assertEqual(call.strip(), "elevatorProgram()")

    def test_the_root_script_names_only_system_programs_and_the_fixed_destinations(self):
        text = script()
        programs = set(re.findall(r"/usr/bin/[a-z]+", text))
        self.assertEqual(programs, {"/usr/bin/mktemp", "/usr/bin/rm", "/usr/bin/install", "/usr/bin/grep"})
        self.assertEqual(sorted(set(re.findall(r"/usr/share/[A-Za-z0-9_./-]+", text))),
                         ["/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service",
                          "/usr/share/xdg-desktop-portal/portals/explorerqt.portal"])
        self.assertNotRegex(text, r"\.local|HOME|~|/opt/|portal-system-files|eval |\bsudo\b|\. /|source ")
        # the arguments are used quoted, only as sources/prefix; nothing is word-split
        self.assertEqual(unquoted_arguments(text), [], "every $1/$2/$3 is inside double quotes")

    def test_rm_is_a_plain_rm_of_the_two_fixed_paths(self):
        self.assertRegex(ELEVATE, r'return \{L\(kRm\), QStringLiteral\("-f"\), QStringLiteral\("--"\), L\(kPortalDest\), L\(kServiceDest\)\};')

    def test_pkexec_never_uses_a_text_agent_on_the_launching_terminal(self):
        self.assertIn('QStringLiteral("--disable-internal-agent")', ELEVATE)

    def test_the_page_never_names_sudo_as_something_it_runs(self):
        self.assertNotRegex(PAGE, r'start\([^)]*sudo|QProcess::(start|execute|startDetached)\([^)]*sudo')
        self.assertNotIn("startDetached", ELEVATE + PAGE)
        self.assertNotIn("QProcess::execute", ELEVATE + PAGE)


if __name__ == "__main__":
    unittest.main()
