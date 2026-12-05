#!/usr/bin/env python3
"""The polkit elevation of the Preferences page (pcmanfm/explorerportalelevate.*, explorerportalpage.cpp) stays small and fixed.

What a unit test with a stand-in for pkexec cannot show: that a RELEASE build (no EXPLORER_TEST_HOOKS) has no way to swap the program that is
elevated, that nothing reads the environment, that the root scripts name only system programs and the fixed paths, and (by RUNNING the two
constant scripts with /usr/bin/sh against a sandbox root: no root, no pkexec) that what root writes is byte for byte the repository's models, that
root reads no file of the user, and that a hostile prefix, a hostile destination or a hostile environment changes nothing. The cases come from the
independent security review of the first version (CR in a comment, FIFO and /dev/zero as a source, link destinations, environment, locales).

SPDX-License-Identifier: GPL-2.0-or-later
"""
from pathlib import Path
import os
import re
import shutil
import stat
import subprocess
import tempfile
import time
import unittest

ROOT = Path(__file__).resolve().parents[1]
ELEVATE = (ROOT / "pcmanfm/explorerportalelevate.cpp").read_text()
HEADER = (ROOT / "pcmanfm/explorerportalelevate.h").read_text()
PAGE = (ROOT / "pcmanfm/explorerportalpage.cpp").read_text()
PORTAL_MODEL = (ROOT / "packaging/portal/explorerqt.portal").read_bytes()
SERVICE_MODEL = (ROOT / "packaging/portal/org.freedesktop.impl.portal.desktop.explorerqt.service.in").read_bytes()

PORTAL_DEST = "/usr/share/xdg-desktop-portal/portals/explorerqt.portal"
SERVICE_DEST = "/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service"
DPKG = "/var/lib/dpkg/info"
TOKEN = re.compile(r'\s*(?:R"(\w*)\((.*?)\)\1"|(\w+)|"((?:[^"\\]|\\.)*)")', re.S)


def concat(text: str, pos: int, known: dict, identifiers: bool):
    """C++ string concatenation from `pos`: raw strings, plain strings, and (when allowed) names of macros that are known."""
    out = []
    while True:
        t = TOKEN.match(text, pos)
        if not t or (t.group(3) is not None and not identifiers):
            break
        pos = t.end()
        if t.group(2) is not None:
            out.append(t.group(2))
        elif t.group(3) is not None:
            out.append(known[t.group(3)])
        else:
            out.append(t.group(4).encode().decode("unicode_escape"))
    return "".join(out), pos


def macros() -> dict:
    return {m.group(1): concat(ELEVATE, m.end(), {}, False)[0] for m in re.finditer(r"^#define (\w+) ", ELEVATE, re.M)}


def literal(name: str) -> str:
    m = re.search(r"const char " + name + r"\[\] =", ELEVATE)
    assert m, name + " not found"
    text, pos = concat(ELEVATE, m.end(), macros(), True)
    assert ELEVATE[pos:pos + 2].strip() == ";", ELEVATE[pos:pos + 20]
    return text


INSTALL = literal("kInstallScript")
REMOVE = literal("kRemoveScript")


def without_comments(text: str) -> str:
    return "\n".join(re.sub(r"^\s*//.*$", "", line) for line in text.split("\n"))


def code_only(text: str) -> str:
    """The script without the bodies of its here-documents (data: comments may say ~/.local, HOME...)."""
    out, end = [], None
    for line in text.split("\n"):
        if end is not None:
            if line == end:
                end = None
            continue
        out.append(line)
        m = re.search(r"<<'?(\w+)'?", line)
        if m:
            end = m.group(1)
    return "\n".join(out)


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


class Sandbox:
    """A root of its own for the scripts: /usr/share and the dpkg lists move below it and `-o root -g root` is dropped (the only changes)."""

    def __init__(self):
        self.dir = Path(tempfile.mkdtemp(prefix="eqt-elev-"))
        self.sys = self.dir / "sys"
        self.tmp = self.dir / "tmp"
        self.dpkg = self.dir / "dpkg"
        for d in (self.sys, self.tmp, self.dpkg):
            d.mkdir()
        self.portal = self.sys / PORTAL_DEST[1:]
        self.service = self.sys / SERVICE_DEST[1:]

    def close(self):
        shutil.rmtree(self.dir, ignore_errors=True)

    def script(self, text: str) -> str:
        return text.replace("/usr/share", str(self.sys) + "/usr/share").replace(DPKG, str(self.dpkg)).replace(" -o root -g root", "")

    def run(self, text: str, *args, env=None, timeout=15):
        e = {"PATH": "/usr/bin:/bin", "TMPDIR": str(self.tmp), "LC_ALL": "C.UTF-8"}
        e.update(env or {})
        argv = [b"/usr/bin/sh", b"-c", self.script(text).encode(), b"explorerqt-system-files"] + [os.fsencode(a) if isinstance(a, (str, Path)) else a for a in args]
        return subprocess.run(argv, env=e, capture_output=True, timeout=timeout, cwd=str(self.dir)).returncode

    def tree(self) -> dict:
        out = {}
        for p in sorted(self.dir.rglob("*")):
            rel = str(p.relative_to(self.dir))
            mode = p.lstat().st_mode
            if stat.S_ISLNK(mode):
                out[rel] = "L:" + os.readlink(p)
            elif stat.S_ISDIR(mode):
                out[rel] = "D"
            elif stat.S_ISREG(mode):
                out[rel] = "F:%o:" % stat.S_IMODE(mode) + p.read_bytes().hex()
            else:
                out[rel] = "O:%o" % mode
        return out

    def write_dest(self, path: Path, data: bytes):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)


class Elevation(unittest.TestCase):
    def setUp(self):
        self.sb = Sandbox()
        self.addCleanup(lambda: self.sb.close())

    def fresh(self):
        self.sb.close()
        self.sb = Sandbox()

    # ---- the C++ side -------------------------------------------------------------------------------------------------------------------------
    def test_nothing_reads_the_environment(self):
        for name, text in (("elevate.cpp", ELEVATE), ("elevate.h", HEADER), ("page.cpp", PAGE)):
            self.assertIsNone(re.search(r"qgetenv|qEnvironmentVariable|getenv|qputenv|QProcessEnvironment|systemEnvironment", without_comments(text)), name)

    def test_the_programs_are_two_system_paths(self):
        self.assertIn('kPkexec = "/usr/bin/pkexec"', HEADER)
        self.assertIn('kSh = "/usr/bin/sh"', HEADER)
        self.assertIn('kPortalDest = "' + PORTAL_DEST + '"', HEADER)
        self.assertIn('kServiceDest = "' + SERVICE_DEST + '"', HEADER)
        self.assertNotIn("kRm", HEADER + ELEVATE)   # no plain rm any more: removal is a constant script that checks first

    def test_pkexec_never_uses_a_text_agent_on_the_launching_terminal(self):
        self.assertIn('QStringLiteral("--disable-internal-agent")', ELEVATE)

    def test_the_elevator_can_only_change_inside_the_test_hooks_block(self):
        m = re.search(r"QString ExplorerPortalPage::elevatorProgram\(\) const \{\n(.*?)\n\}\n", PAGE, re.S)
        self.assertTrue(m)
        self.assertRegex(m.group(1), r"#ifdef EXPLORER_TEST_HOOKS\n.*\.elevator.*\n.*\n#endif\n\s*return QString::fromLatin1\(ExplorerPortalElevate::kPkexec\);")
        self.assertEqual(len(re.findall(r"\.elevator\b", PAGE)), 1, "the injected elevator is read in exactly one place")
        self.assertEqual(len(re.findall(r"startInstall\(|startRemove\(", PAGE)), 2)
        for call in re.findall(r"job_->start(?:Install|Remove)\((elevatorProgram\(\)|[^,)]*)", PAGE):
            self.assertEqual(call.strip(), "elevatorProgram()")

    def test_the_test_hooks_of_the_job_exist_only_in_a_hooks_build(self):
        # declared and defined inside #ifdef; the strings of the hooks are not in a Release binary (scripts/verify-deb.sh checks the binaries)
        for text in (HEADER, ELEVATE):
            m = re.search(r"#ifdef EXPLORER_TEST_HOOKS\n(.*?)#endif", without_comments(text), re.S)
            self.assertTrue(m)
            for hook in ("setSignalFunctionForTesting", "setMaxWaitForTesting", "setEscalationForTesting"):
                self.assertIn(hook, m.group(1))
                self.assertEqual(without_comments(text).count(hook), 1, hook)

    def test_nothing_waits_for_the_process_after_pkexec_started(self):
        # Qt 6.4's ~QProcess kills and waits up to 30 s in the UI thread: a running QProcess is never destroyed, it is handed to a Reaper
        code = without_comments(ELEVATE)
        self.assertNotRegex(code, r"waitFor(Finished|Started|ReadyRead|BytesWritten)|[.>]kill\(\)|[.>]terminate\(\)|QEventLoop|QThread::")
        self.assertNotRegex(without_comments(PAGE), r"waitFor(Finished|Started)|QEventLoop")
        self.assertIn("Job::~Job() {", code)
        self.assertEqual(code.count("new Reaper(process_"), 2)

    def test_the_page_never_names_sudo_as_something_it_runs(self):
        self.assertNotRegex(PAGE, r'start\([^)]*sudo|QProcess::(start|execute|startDetached)\([^)]*sudo')
        self.assertNotIn("startDetached", ELEVATE + PAGE)
        self.assertNotIn("QProcess::execute", ELEVATE + PAGE)

    def test_the_app_writes_nothing_for_root_to_read(self):
        # root generates both files itself: the app has no temporary directory, no rendering, no file handed over
        code = without_comments(ELEVATE + HEADER + PAGE)
        self.assertNotRegex(code, r"QTemporaryDir|QSaveFile|render\(|Rendered|contentIsAcceptable|temp-write|temp-dir")
        self.assertEqual(len(re.findall(r"installProgramArguments\(", without_comments(ELEVATE))), 2)   # its definition and its one use

    # ---- the two scripts as TEXT ---------------------------------------------------------------------------------------------------------------
    def test_the_first_line_says_what_the_polkit_window_is_about(self):
        # polkit shows the first 38 and the last 37 characters of `<program> <arguments>`
        # the line is in ENGLISH (the default language of the app; the script text is not translated)
        for text, word in ((INSTALL, "install"), (REMOVE, "remove")):
            self.assertEqual(text.split("\n")[0], "# ExplorerQt: " + word + " the portal files")
            self.assertIn("# ExplorerQt: " + word, ("/usr/bin/sh -c " + text)[:38])
            self.assertTrue(text.split("\n")[0].isascii())
            self.assertNotRegex(text.split("\n")[0], r"arquivos|instalar|remover")

    def test_the_root_scripts_name_only_system_programs_and_the_fixed_paths(self):
        for name, text, programs in (("install", INSTALL, {"/usr/bin/mktemp", "/usr/bin/rm", "/usr/bin/install", "/usr/bin/grep", "/usr/bin/cat"}),
                                     ("remove", REMOVE, {"/usr/bin/rm", "/usr/bin/grep"})):
            code = code_only(text)
            self.assertEqual(set(re.findall(r"/usr/bin/[a-z]+", code)), programs, name)
            self.assertEqual(sorted(set(re.findall(r"/usr/share/[A-Za-z0-9_./-]+", code))), sorted([PORTAL_DEST, SERVICE_DEST]), name)
            self.assertEqual(sorted(set(re.findall(r"/var/lib/dpkg/info/[A-Za-z0-9_.:*/-]+", code))), [DPKG + "/explorerqt.list", DPKG + "/explorerqt:*.list"], name)
            self.assertNotRegex(code, r"\.local|HOME|~|/opt/|portal-system-files|\beval\b|\bsudo\b|\bsource\b|^\s*\. |/home/", name)
            self.assertNotRegex(code, r"\$[2-9]|\$\{[2-9]", name)   # at most ONE datum from the caller
            self.assertEqual(unquoted_arguments(code), [], name + ": every $1 is inside double quotes")
            self.assertNotRegex(code, r"\bset -[a-z]*e", name + ": `set -e` ignores what sits inside `if`; every status is checked by hand")
            for line in code.split("\n"):
                if "/usr/bin/grep" in line:
                    self.assertIn("; r=$?", line, line)   # grep exit 2 is an ERROR, never "no match"
                    self.assertNotRegex(line, r"^\s*(if|while|until)\b|!\s*/usr|\|\|", line)
                if re.search(r"/usr/bin/(install|mktemp|cat|rm)\b", line) and not line.startswith("trap"):
                    self.assertIn("|| exit 5", line, line)
        # the install script reads no file named by the caller
        self.assertNotRegex(code_only(INSTALL), r'<\s*"|cat[^\n]*"\$1"|install[^\n]*"\$1"|grep[^\n]*"\$1"')
        self.assertIn('[ $# -eq 1 ] || exit 2', INSTALL)
        self.assertIn('[ $# -eq 0 ] || exit 2', REMOVE)

    def test_the_embedded_text_is_the_repository_model(self):
        m = macros()
        self.assertEqual(m["EXPLORERQT_PORTAL_TEXT"].encode(), PORTAL_MODEL)
        head, tail = SERVICE_MODEL.decode().split("@PREFIX@")
        self.assertEqual(m["EXPLORERQT_SERVICE_HEAD"], head)
        self.assertEqual(m["EXPLORERQT_SERVICE_TAIL"], tail)
        for data in (PORTAL_MODEL, SERVICE_MODEL):
            self.assertNotRegex(data.decode(), r"[$`\\\r]")   # nothing the unquoted here-document would expand or eat

    # ---- the two scripts RUN (sh against a sandbox root; no root, no pkexec) -------------------------------------------------------------------
    def installed(self):
        return self.sb.portal.read_bytes(), self.sb.service.read_bytes()

    def test_root_writes_byte_for_byte_the_models_in_every_locale(self):
        for locale in ("C", "C.UTF-8", "pt_BR.UTF-8", "tr_TR.UTF-8"):
            for prefix in ("/opt/explorerqt", "/home/u/.local/opt/explorerqt/current", "/a_b.c-d/x", "/tmpfoo/x", "/" + "a" * 199):
                self.fresh()
                self.assertEqual(self.sb.run(INSTALL, prefix, env={"LC_ALL": locale}), 0, (locale, prefix))
                portal, service = self.installed()
                self.assertEqual(portal, PORTAL_MODEL, locale)
                self.assertEqual(service, SERVICE_MODEL.replace(b"@PREFIX@", prefix.encode()), (locale, prefix))
                for dest in (self.sb.portal, self.sb.service):
                    self.assertEqual(stat.S_IMODE(dest.stat().st_mode), 0o644)
                    self.assertFalse(dest.is_symlink())
                self.assertEqual(list(self.sb.tmp.iterdir()), [], "root's private directory is removed")
                self.assertEqual(self.sb.run(INSTALL, prefix), 0)   # a second run over its own files is an update
                self.assertEqual(self.installed()[1], SERVICE_MODEL.replace(b"@PREFIX@", prefix.encode()))

    def test_a_hostile_prefix_is_refused_and_nothing_is_created(self):
        hostile = ["", "rel/x", "-x", "/", "/opt/a b", "/opt/../etc", "/opt/a..b", "/a//b", "/a/./b", "/a/.", "/a/b/", "/opt/a\nb", "/opt/a\rb", "/opt/a\tb", "/opt/a;id",
                   "/opt/$(touch HIT)", "/opt/`touch HIT`", "/opt/a*", "/opt/a?", "/opt/a'b", '/opt/a"b', "/opt/a\\b", "/opt/a%sb", "/opt/a|b", "/opt/a&b", "/opt/a<b", "/opt/é",
                   "/opt/a\u202eb", "/opt/a\u2066b", "/opt/a\u200bb", "/opt/a\u0085b", "/opt/a\u2028b", b"/opt/a\xff\xfeb", b"/opt/a\xc0\xafb", b"/opt/a\x7fb", b"/opt/a\x1bb",
                   "/" + "a" * 201, "/tmp/x", "/tmp", "/var/tmp/x", "/run/user/1000/x", "/run", "/dev/shm/x", "/proc/self/x", "/sys/class/x"]
        for prefix in hostile:
            before = self.sb.tree()
            self.assertEqual(self.sb.run(INSTALL, prefix), 2, repr(prefix))
            self.assertEqual(self.sb.tree(), before, repr(prefix))
            self.assertFalse((self.sb.dir / "HIT").exists())
        with self.assertRaises(ValueError):   # a NUL cannot travel in an argv at all (execve ends the string there)
            self.sb.run(INSTALL, b"/opt/a\x00b")

    def test_the_review_attack_with_a_cr_comment_has_no_way_in(self):
        # the review's proof: the source file of the user had `#x<CR>Exec=/usr/bin/touch PWNED` in a comment, root's grep accepted it and D-Bus read two
        # lines. Now root reads no file of the user: the old call shape is refused whatever the files hold, and nothing is installed.
        evil = self.sb.dir / "evil"
        evil.mkdir()
        (evil / "p").write_bytes(PORTAL_MODEL)
        (evil / "s").write_bytes(SERVICE_MODEL.replace(b"@PREFIX@", b"/opt/x") + b"#x\rExec=/usr/bin/touch " + str(self.sb.dir / "PWNED").encode() + b"\n")
        before = self.sb.tree()
        self.assertEqual(self.sb.run(INSTALL, evil / "p", evil / "s", "/opt/x"), 2)
        self.assertEqual(self.sb.tree(), before)
        self.assertEqual(self.sb.run(INSTALL, "/opt/x"), 0)   # the one-argument shape installs only what the models say
        self.assertNotIn(b"\r", self.installed()[1])
        self.assertNotIn(b"PWNED", self.installed()[1])

    def test_root_never_opens_a_file_it_is_handed(self):
        fifo = self.sb.dir / "fifo"
        os.mkfifo(fifo)
        big = self.sb.dir / "big"
        big.write_bytes(b"#" * 1000 + b"\n")
        os.symlink("/dev/zero", self.sb.dir / "zero")
        os.symlink("/etc/shadow", self.sb.dir / "shadow")
        t0 = time.time()
        for args in ((fifo, fifo, "/opt/x"), (self.sb.dir / "zero", self.sb.dir / "zero", "/opt/x"), (self.sb.dir / "shadow", big, "/opt/x"), ("/opt/x", fifo)):
            self.assertEqual(self.sb.run(INSTALL, *args, timeout=5), 2)
        self.assertEqual(self.sb.run(REMOVE, fifo, timeout=5), 2)
        self.assertLess(time.time() - t0, 4)
        self.assertFalse(self.sb.portal.exists() or self.sb.service.exists())

    def test_the_environment_of_the_caller_changes_nothing(self):
        hit = self.sb.dir / "HIT"
        hook = self.sb.dir / "hook.sh"
        hook.write_text("touch " + str(hit) + "\n")
        evil = self.sb.dir / "evilbin"
        evil.mkdir()
        for tool in ("grep", "install", "mktemp", "cat", "rm", "touch"):
            (evil / tool).write_text("#!/bin/sh\ntouch " + str(hit) + "\n")
            (evil / tool).chmod(0o755)
        env = {"IFS": "/", "ENV": str(hook), "BASH_ENV": str(hook), "LD_PRELOAD": "/nonexistent", "SHELLOPTS": "xtrace", "PATH": str(evil) + ":/usr/bin", "CDPATH": str(self.sb.dir)}
        self.assertEqual(self.sb.run(INSTALL, "/opt/x", env=env), 0)
        self.assertFalse(hit.exists(), "something of the caller's environment ran")
        self.assertEqual(self.installed()[0], PORTAL_MODEL)
        self.assertEqual(self.sb.run(REMOVE, env=env), 0)
        self.assertFalse(hit.exists())
        self.assertFalse(self.sb.portal.exists() or self.sb.service.exists())

    def test_install_replaces_what_is_ours_and_refuses_what_is_not(self):
        def canary():
            return self.sb.dir / "canary"

        def link(dest, target):
            dest.parent.mkdir(parents=True)
            os.symlink(target, dest)

        refused = {
            "foreign portal": lambda: self.sb.write_dest(self.sb.portal, b"[portal]\nDBusName=other\n"),
            "foreign service": lambda: self.sb.write_dest(self.sb.service, b"[D-BUS Service]\nName=other\nExec=/bin/true\n"),
            "service is a link to a secret": lambda: link(self.sb.service, canary()),
            "portal is a link to a secret": lambda: link(self.sb.portal, canary()),
            "service is a dangling link": lambda: link(self.sb.service, "/nonexistent/x"),
            "service is a directory": lambda: self.sb.service.mkdir(parents=True),
            "portal is a FIFO": lambda: (self.sb.portal.parent.mkdir(parents=True), os.mkfifo(self.sb.portal)),
            "portal of the package": lambda: (self.sb.write_dest(self.sb.portal, PORTAL_MODEL), (self.sb.dpkg / "explorerqt.list").write_text("/opt\n" + str(self.sb.portal) + "\n")),
            "service of a multiarch package": lambda: (self.sb.write_dest(self.sb.service, b"# Installed by ExplorerQt\n"), (self.sb.dpkg / "explorerqt:amd64.list").write_text(str(self.sb.service) + "\n")),
        }
        for name, make in refused.items():
            self.fresh()
            canary().write_bytes(b"root-only-canary\n# Installed by ExplorerQt\n")
            make()
            before = self.sb.tree()
            self.assertEqual(self.sb.run(INSTALL, "/opt/x", timeout=5), 3, name)
            self.assertEqual(self.sb.tree(), before, name)   # nothing written, not even the other (good) destination; no private directory left
        self.fresh()   # a hardlink to a file of somebody else: no marker -> refused, the victim unchanged
        victim = self.sb.dir / "victim"
        victim.write_bytes(b"VICTIM\n")
        self.sb.portal.parent.mkdir(parents=True)
        os.link(victim, self.sb.portal)
        self.assertEqual(self.sb.run(INSTALL, "/opt/x"), 3)
        self.assertEqual(victim.read_bytes(), b"VICTIM\n")
        self.fresh()   # ours (marker, not listed by a package) is replaced
        self.sb.write_dest(self.sb.portal, b"# Installed by ExplorerQt\nold\n")
        self.sb.write_dest(self.sb.service, b"# Installed by ExplorerQt\nExec=/old\n")
        self.assertEqual(self.sb.run(INSTALL, "/opt/x"), 0)
        self.assertEqual(self.installed(), (PORTAL_MODEL, SERVICE_MODEL.replace(b"@PREFIX@", b"/opt/x")))
        self.fresh()   # directories made for the files are 0755 whatever the umask root works with
        self.assertEqual(self.sb.run(INSTALL, "/opt/x"), 0)
        for d in (self.sb.portal.parent, self.sb.service.parent):
            self.assertEqual(stat.S_IMODE(d.stat().st_mode), 0o755)

    def test_remove_checks_every_path_as_root_before_deleting_anything(self):
        ours = b"# Installed by ExplorerQt\nx\n"
        sb = lambda: self.sb
        cases = [
            ("both ours", lambda: (sb().write_dest(sb().portal, ours), sb().write_dest(sb().service, ours)), 0, True),
            ("only one", lambda: sb().write_dest(sb().service, ours), 0, True),
            ("none", lambda: None, 0, True),
            ("service foreign", lambda: (sb().write_dest(sb().portal, ours), sb().write_dest(sb().service, b"[x]\n")), 3, False),
            ("portal foreign", lambda: (sb().write_dest(sb().portal, b"[x]\n"), sb().write_dest(sb().service, ours)), 3, False),
            ("portal is a link", lambda: (sb().write_dest(sb().service, ours), sb().portal.parent.mkdir(parents=True), os.symlink(sb().dir / "canary", sb().portal)), 3, False),
            ("service dangling link", lambda: (sb().write_dest(sb().portal, ours), sb().service.parent.mkdir(parents=True), os.symlink("/nonexistent/x", sb().service)), 3, False),
            ("service is a directory", lambda: (sb().write_dest(sb().portal, ours), sb().service.mkdir(parents=True)), 3, False),
            ("portal of the package", lambda: (sb().write_dest(sb().portal, ours), sb().write_dest(sb().service, ours), (sb().dpkg / "explorerqt.list").write_text(str(sb().portal) + "\n")), 3, False),
            ("service of a multiarch package", lambda: (sb().write_dest(sb().portal, ours), sb().write_dest(sb().service, ours), (sb().dpkg / "explorerqt:amd64.list").write_text("/opt\n" + str(sb().service) + "\n")), 3, False),
        ]
        for name, make, rc, removed in cases:
            self.fresh()
            (self.sb.dir / "canary").write_bytes(b"canary\n")
            make()
            before = self.sb.tree()
            self.assertEqual(self.sb.run(REMOVE), rc, name)
            gone = not os.path.lexists(self.sb.portal) and not os.path.lexists(self.sb.service)
            self.assertEqual(gone, removed, name)
            if not removed:
                self.assertEqual(self.sb.tree(), before, name)   # BOTH files stay when one is refused
            self.assertEqual((self.sb.dir / "canary").read_bytes(), b"canary\n")

    def test_verify_deb_checks_the_binaries_carry_no_test_hooks(self):
        text = (ROOT / "scripts/verify-deb.sh").read_text()
        for needle in ("EXPLORERQT_PORTAL_SYSROOT", "EXPLORERQT_FD_TEST_SCRIPT"):
            self.assertIn(needle, text)


if __name__ == "__main__":
    unittest.main()
