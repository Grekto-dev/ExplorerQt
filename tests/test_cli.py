#!/usr/bin/env python3
"""Runtime safety boundary checks; use a separate D-Bus session.

SPDX-License-Identifier: GPL-2.0-or-later
"""
import os
from pathlib import Path
import signal
import subprocess
import tempfile
import time
import unittest

BINARY = Path(os.environ.get('EXPLORER_BINARY', Path(__file__).resolve().parents[1]/'build/pcmanfm/explorerqt'))


class CommandLineSafety(unittest.TestCase):
    def run_cli(self, arguments, **extra_env):
        with tempfile.TemporaryDirectory(prefix='explorer-cli-') as config:
            env = dict(os.environ, QT_QPA_PLATFORM='offscreen', XDG_CONFIG_HOME=config,
                       XDG_CACHE_HOME=str(Path(config)/'cache'), XDG_DATA_HOME=str(Path(config)/'data'), **extra_env)
            return subprocess.run([str(BINARY), *arguments], env=env, text=True,
                                  capture_output=True, timeout=10, check=False)

    def test_version_uses_the_fork_version_but_keeps_the_executable_name(self):
        result = self.run_cli(['--version'])
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.strip(), 'explorerqt 0.5.0')

    def run_without_display(self, arguments):
        # An SSH session or a container: no X server, no Wayland socket and no platform chosen by the caller.
        with tempfile.TemporaryDirectory(prefix='explorer-cli-') as config:
            env = {k: v for k, v in os.environ.items() if k not in ('DISPLAY', 'WAYLAND_DISPLAY', 'QT_QPA_PLATFORM')}
            env.update(XDG_CONFIG_HOME=config, XDG_CACHE_HOME=str(Path(config)/'cache'), XDG_DATA_HOME=str(Path(config)/'data'),
                       EXPLORERQT_LANG='en')
            return subprocess.run([str(BINARY), *arguments], env=env, text=True, capture_output=True, timeout=10, check=False)

    def test_version_and_help_work_without_a_display(self):
        for arguments, expected in ((['--version'], 'explorerqt 0.5.0'), (['-v'], 'explorerqt 0.5.0'),
                                    (['--help'], 'Run ExplorerQt as a daemon'), (['-h'], 'Run ExplorerQt as a daemon')):
            with self.subTest(arguments=arguments):
                result = self.run_without_display(arguments)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertIn(expected, result.stdout)
                self.assertNotIn('qt.qpa', result.stderr)
                self.assertNotIn('Aborted', result.stderr)

    def test_help_names_this_application_in_the_option_descriptions(self):
        result = self.run_cli(['--help'], EXPLORERQT_LANG='en')
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn('Run ExplorerQt as a daemon', result.stdout)
        self.assertIn('Quit ExplorerQt', result.stdout)
        self.assertNotIn('PCManFM-Qt', result.stdout)

    def test_desktop_takeover_options_return_failure(self):
        for arguments in (['--desktop'], ['--desktop-off'], ['--desktop-pref','general'],
                          ['--set-wallpaper','/nonexistent'], ['--wallpaper-mode','fit'], ['--daemon-mode']):
            with self.subTest(arguments=arguments):
                result = self.run_cli(arguments)
                self.assertEqual(result.returncode,1,result.stderr)
                self.assertIn('Unsupported option',result.stderr)

    def test_unsafe_profile_names_return_failure(self):
        for profile in ('../outside','/absolute','a/b','..'):
            with self.subTest(profile=profile):
                result = self.run_cli(['--profile',profile])
                self.assertEqual(result.returncode,1,result.stderr)
                self.assertIn('Invalid profile name',result.stderr)


class RunningInstance(unittest.TestCase):
    """Second-instance and no-bus behaviour (run under dbus-run-session)."""
    SERVICE = 'org.grekto.ExplorerQt'

    def make_env(self, home, **extra):
        return dict(os.environ, QT_QPA_PLATFORM='offscreen', HOME=home, XDG_CONFIG_HOME=home + '/cfg',
                    XDG_CACHE_HOME=home + '/cache', XDG_DATA_HOME=home + '/data', **extra)

    def start_primary(self, home):
        env = self.make_env(home)
        primary = subprocess.Popen([str(BINARY), '-n', home], env=env, text=True,
                                   stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        self.addCleanup(self.stop, primary)
        deadline = time.time() + 15
        while time.time() < deadline:
            probe = subprocess.run(['gdbus', 'introspect', '--session', '--dest', self.SERVICE,
                                    '--object-path', '/Application'], capture_output=True, env=env)
            if probe.returncode == 0:
                return env
            time.sleep(0.2)
        self.fail('primary instance never registered on D-Bus')

    @staticmethod
    def stop(proc):
        if proc.poll() is None:
            proc.send_signal(signal.SIGTERM)
            try:
                proc.wait(5)
            except subprocess.TimeoutExpired:
                proc.kill()
        if proc.stderr:
            proc.stderr.close()

    def second(self, env, arguments, timeout=8):
        started = time.time()
        try:
            result = subprocess.run([str(BINARY), *arguments], env=env, text=True, capture_output=True, timeout=timeout)
        except subprocess.TimeoutExpired:
            self.fail('second instance blocked for %ss with %r' % (timeout, arguments))
        return result, time.time() - started

    def test_second_instance_missing_folder_fails_fast_with_message(self):
        with tempfile.TemporaryDirectory(prefix='explorer-p4-') as home:
            env = self.start_primary(home)
            result, elapsed = self.second(env, [home + '/does-not-exist-p4'])
            self.assertLess(elapsed, 5, result.stderr)
            self.assertNotEqual(result.returncode, 0, result.stderr)
            self.assertIn('does-not-exist-p4', result.stderr)

    # Clean-system test of 0.3.5: a missing FILE whose folder exists ('nao existe.exe', also as a file:// URI) failed with rc=1 and opened
    # nothing; its folder opens now (rc 0). With no folder either, the error stays.
    def test_second_instance_missing_file_in_an_existing_folder_succeeds(self):
        with tempfile.TemporaryDirectory(prefix='explorer-p15-') as home:
            env = self.start_primary(home)
            os.makedirs(home + '/D')
            for argument in (home + '/D/nao existe.exe', 'file://' + home.replace(' ', '%20') + '/D/nao%20existe.exe'):
                with self.subTest(argument=argument):
                    result, elapsed = self.second(env, [argument])
                    self.assertLess(elapsed, 5, result.stderr)
                    self.assertEqual(result.returncode, 0, result.stderr)
                    self.assertNotIn('no such file or directory', result.stderr)
            result, _ = self.second(env, [home + '/no-folder-p15/nao existe.exe'])
            self.assertNotEqual(result.returncode, 0, result.stderr)
            self.assertIn('no such file or directory', result.stderr)

    def test_tilde_is_expanded_on_the_command_line(self):
        with tempfile.TemporaryDirectory(prefix='explorer-p4-') as home:
            env = self.start_primary(home)
            result, _ = self.second(env, ['~/nope-p4'])
            self.assertNotEqual(result.returncode, 0, result.stderr)
            self.assertIn(home + '/nope-p4', result.stderr)
            result, elapsed = self.second(env, ['~'])
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertLess(elapsed, 5)

    @staticmethod
    def menu_cached_present():
        return any(os.access(c, os.X_OK) for c in (
            '/usr/lib/menu-cache/menu-cached', '/usr/lib/x86_64-linux-gnu/menu-cache/menu-cached',
            '/usr/lib/aarch64-linux-gnu/menu-cache/menu-cached', '/usr/lib64/menu-cache/menu-cached',
            '/usr/libexec/menu-cache/menu-cached'))

    def test_second_instance_refuses_menu_paths_without_menu_cached(self):
        if self.menu_cached_present():
            self.skipTest('menu-cached is installed: menu:// is usable here')
        with tempfile.TemporaryDirectory(prefix='explorer-p4-') as home:
            env = self.start_primary(home)
            for arg in ('menu://applications/', 'menu://applications/Utility', 'menu://applications/Utility/x.desktop'):
                with self.subTest(arg=arg):
                    result, elapsed = self.second(env, [arg])
                    self.assertLess(elapsed, 5, result.stderr)
                    self.assertNotEqual(result.returncode, 0, result.stderr)
                    self.assertIn('menu:', result.stderr)
            # the primary survived (a libmenu-cache abort would have taken it down)
            result, _ = self.second(env, [home])
            self.assertEqual(result.returncode, 0, result.stderr)

    def test_without_session_bus_it_never_exits_silently(self):
        with tempfile.TemporaryDirectory(prefix='explorer-p4-') as home:
            env = self.make_env(home, DBUS_SESSION_BUS_ADDRESS='unix:path=' + home + '/no-bus')
            proc = subprocess.Popen([str(BINARY), '-n', home], env=env, text=True,
                                    stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
            self.addCleanup(self.stop, proc)
            time.sleep(3)
            if proc.poll() is None:
                return  # works without single-instance support
            err = proc.stderr.read()
            self.assertNotEqual(proc.returncode, 0, 'silent rc=0 exit without a bus')
            self.assertTrue(err.strip(), 'no explanation on stderr')


class FileDialogCli(unittest.TestCase):
    """`explorerqt --file-dialog ...` (FD-5): exit codes, formats, abuse of argv, no side effects.

    The answer of the dialog comes from EXPLORERQT_FD_TEST_SCRIPT, honoured only by a build with EXPLORER_TEST_HOOKS (no GUI is created then);
    EXPLORERQT_FD_TEST_DUMP receives the request as the process parsed it.
    """
    SERVICE = 'org.grekto.ExplorerQt'

    def setUp(self):
        self.home = tempfile.mkdtemp(prefix='fd-cli-')
        self.addCleanup(lambda: subprocess.run(['rm', '-rf', self.home], check=False))
        self.cfg = {k: os.path.join(self.home, k) for k in ('cfg', 'data', 'cache')}
        for d in self.cfg.values():
            os.mkdir(d)
        probe = self.fd(['open'], script={'action': 'accept', 'files': ['/tmp/probe']})
        if probe.returncode != 0 or probe.stdout != '/tmp/probe\n':
            self.skipTest('the binary was built without EXPLORER_TEST_HOOKS')

    def env(self, **extra):
        env = dict(os.environ, QT_QPA_PLATFORM='offscreen', HOME=self.home, XDG_CONFIG_HOME=self.cfg['cfg'],
                   XDG_DATA_HOME=self.cfg['data'], XDG_CACHE_HOME=self.cfg['cache'])
        env.pop('EXPLORERQT_FD_TEST_SCRIPT', None)
        env.pop('EXPLORERQT_FD_TEST_DUMP', None)
        env.update(extra)
        return env

    def fd(self, arguments, script=None, dump=None, timeout=15, raw=False, env=None):
        import json
        extra = {}
        if script is not None:
            extra['EXPLORERQT_FD_TEST_SCRIPT'] = json.dumps(script)
        if dump:
            extra['EXPLORERQT_FD_TEST_DUMP'] = dump
        e = self.env(**extra)
        if env:
            e.update(env)
        return subprocess.run([str(BINARY), '--file-dialog', *arguments], env=e, text=not raw, capture_output=True,
                              timeout=timeout, check=False)

    def test_exit_codes_accepted_cancelled_and_usage_error(self):
        accepted = self.fd(['open'], script={'action': 'accept', 'files': ['/tmp/a b.txt']})
        self.assertEqual((accepted.returncode, accepted.stdout, accepted.stderr), (0, '/tmp/a b.txt\n', ''))
        cancelled = self.fd(['open'], script={'action': 'cancel'})
        self.assertEqual((cancelled.returncode, cancelled.stdout, cancelled.stderr), (1, '', ''))
        bad = self.fd(['open', '--bogus'], script={'action': 'accept', 'files': ['/tmp/x']})
        self.assertEqual(bad.returncode, 2)
        self.assertEqual(bad.stdout, '')
        self.assertTrue(bad.stderr.startswith('explorerqt: --file-dialog: unknown option'), bad.stderr)
        self.assertEqual(len(bad.stderr.strip().splitlines()), 2, bad.stderr)   # message + hint
        helped = self.fd(['--help'])
        self.assertEqual(helped.returncode, 0)
        self.assertIn('Exit code: 0 chosen, 1 cancelled, 2 usage error', helped.stdout)

    def test_output_formats_carry_hostile_names_without_interpretation(self):
        import json
        names = ['/tmp/plain.txt', '/tmp/a\nb.txt', '/tmp/q"uote\\.txt', '/tmp/\u202etxt.exe', '/tmp/açúcar e café.txt']
        script = {'action': 'accept', 'files': names, 'filter': 'Texto (*.txt)'}
        lines = self.fd(['open-multiple'], script=script)
        self.assertEqual(lines.returncode, 2, 'a path with a newline cannot be listed one per line')
        self.assertEqual(lines.stdout, '')
        self.assertIn('newline', lines.stderr)
        z = self.fd(['open-multiple', '--print0'], script=script, raw=True)
        self.assertEqual(z.returncode, 0)
        self.assertEqual(z.stdout.split(b'\0')[:-1], [n.encode() for n in names])
        self.assertTrue(z.stdout.endswith(b'\0'))
        j = self.fd(['open-multiple', '--json'], script=script)
        self.assertEqual(j.returncode, 0)
        self.assertEqual(len(j.stdout.strip().splitlines()), 1)
        self.assertEqual(json.loads(j.stdout), {'accepted': True, 'files': names, 'filter': 'Texto (*.txt)'})
        c = self.fd(['open', '--json'], script={'action': 'cancel'})
        self.assertEqual(c.returncode, 1)
        self.assertEqual(json.loads(c.stdout), {'accepted': False, 'files': [], 'filter': ''})
        plain = self.fd(['open-multiple'], script={'action': 'accept', 'files': names[:1] + names[4:]})
        self.assertEqual(plain.stdout, '/tmp/plain.txt\n/tmp/açúcar e café.txt\n')

    def test_the_request_reaches_the_dialog_exactly_as_typed(self):
        import json
        dump = os.path.join(self.home, 'request.json')
        nasty = ' a\nb "q" \\ $(touch %s/pwned) `x` ; | & é\u202e ' % self.home
        r = self.fd(['save', '--title', '--json', '--dir=/tmp/--x', '--name', nasty, '--filter', 'Texto (*.txt *.md);;Todos (*)',
                     '--selected-filter=Todos (*)', '--default-suffix', 'txt', '--no-confirm-overwrite', '--hide-filter-details',
                     '--accept-label', '&Gravar', '--parent-xid', '0x10'], script={'action': 'cancel'}, dump=dump)
        self.assertEqual(r.returncode, 1, r.stderr)
        with open(dump) as handle:
            got = json.load(handle)
        self.assertEqual(got['title'], '--json')   # a value, not an option
        self.assertEqual(got['dir'], '/tmp/--x')
        self.assertEqual(got['name'], nasty)
        self.assertEqual(got['filter'], 'Texto (*.txt *.md);;Todos (*)')
        self.assertEqual(got['selectedFilter'], 'Todos (*)')
        self.assertEqual(got['defaultSuffix'], 'txt')
        self.assertEqual((got['noConfirmOverwrite'], got['hideFilterDetails'], got['parentXid'], got['mode']), (True, True, '16', 2))
        self.assertEqual(got['format'], 0)   # the "--json" was the title, not the format
        self.assertFalse(os.path.exists(os.path.join(self.home, 'pwned')), 'an argument was interpreted by a shell')
        for mode, number in (('open', 0), ('open-multiple', 1), ('save', 2), ('folder', 3)):
            self.fd([mode], script={'action': 'cancel'}, dump=dump)
            with open(dump) as handle:
                self.assertEqual(json.load(handle)['mode'], number, mode)
        self.fd(['open', '--multiple'], script={'action': 'cancel'}, dump=dump)
        with open(dump) as handle:
            self.assertEqual(json.load(handle)['mode'], 1)

    def test_abuse_of_argv_is_a_clean_usage_error(self):
        script = {'action': 'accept', 'files': ['/tmp/never']}
        cases = [[], ['bogus'], ['open', 'save'], ['open', '--'], ['open', '--', '--json'], ['open', '/etc/passwd'], ['open', '--title'],
                 ['open', '--title', 'a', '--title', 'b'], ['open', '--json', '--print0'], ['open', '--json=yes'], ['save', '--multiple'],
                 ['open', '--parent-xid', '0'], ['open', '--parent-xid', '-1'], ['open', '--parent-xid', '99999999999'], ['open', '--parent-xid', 'x'],
                 ['save', '--default-suffix', '../../etc'], ['open', '--title', 'a' * 5000], ['open', '--filter', 'a' * 20000],
                 ['open', '--dir', 'é' * 2100], ['open'] + ['--name'] * 80, ['OPEN'], ['open', '-t', 'x'], ['--open'], ['open', '--TITLE', 'x'],
                 ['open', '--=x'], ['open', '--title=a', '--title=b'], ['', 'open'], ['open', ''], ['open', '\n'], ['open', '--file-dialog']]
        for arguments in cases:
            with self.subTest(arguments=[a[:30] for a in arguments]):
                r = self.fd(arguments, script=script)
                self.assertEqual(r.returncode, 2, (r.stdout, r.stderr[:300]))
                self.assertEqual(r.stdout, '')
                self.assertTrue(r.stderr.startswith('explorerqt: --file-dialog: '), r.stderr[:200])
                self.assertLess(len(r.stderr), 600)   # an enormous argument is not echoed back
        # a huge argument (the kernel allows 128 KiB per argument) does not hang or crash
        r = self.fd(['open', '--title', 'x' * 120000], script=script)
        self.assertEqual(r.returncode, 2)
        self.assertLess(len(r.stderr), 600)
        # bytes that are not UTF-8 are data, not a crash
        r = subprocess.run([str(BINARY), '--file-dialog', 'open', '--title', b'\xff\xfe\x80'], env=self.env(EXPLORERQT_FD_TEST_SCRIPT='{"action":"cancel"}'),
                           capture_output=True, timeout=15)
        self.assertEqual(r.returncode, 1, r.stderr)

    def bus(self, env, method, *args):
        return subprocess.run(['gdbus', 'call', '--session', '--dest', 'org.freedesktop.DBus', '--object-path', '/org/freedesktop/DBus',
                               '--method', 'org.freedesktop.DBus.' + method, *args], capture_output=True, text=True, env=env, timeout=10)

    def test_it_never_registers_the_service_so_main_runs_it_before_the_application(self):
        # PCManFM::Application registers org.grekto.ExplorerQt in its constructor: while the dialog process is alive nobody may own the name
        env = self.env(EXPLORERQT_FD_TEST_SCRIPT='{"action":"wait","ms":2500}')
        proc = subprocess.Popen([str(BINARY), '--file-dialog', 'open'], env=env, text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        self.addCleanup(RunningInstance.stop, proc)
        time.sleep(1.0)
        self.assertIsNone(proc.poll(), 'the dialog process should still be waiting')
        owned = self.bus(env, 'NameHasOwner', self.SERVICE)
        self.assertEqual(owned.returncode, 0, owned.stderr)
        self.assertIn('false', owned.stdout, 'the dialog process registered the single-instance service')
        sockets = [os.readlink('/proc/%d/fd/%s' % (proc.pid, fd)) for fd in os.listdir('/proc/%d/fd' % proc.pid)]
        self.assertEqual([s for s in sockets if s.startswith('socket:')], [], 'the dialog process opened a socket (D-Bus?)')
        out, err = proc.communicate(timeout=10)
        self.assertEqual(proc.returncode, 1, err)
        self.assertEqual(out, '')

    # ---- FD-10: the language of the CLI = the app's (env, then the profile's saved language, then the desktop locale), read only ----------------------
    # The dialog the portal backend opens must speak the language the user saved in the app. EXPLORERQT_FD_TEST_LANGDUMP makes the real process (after
    # the QApplication, before any window) write what it resolved; EXPLORERQT_FD_TEST_QMDIR points at the build's catalogues.
    def lang(self, saved=None, arguments=('open',), profile='default', env=None, before=()):
        import json
        if saved is not None:
            folder = os.path.join(self.cfg['cfg'], 'explorerqt', profile)
            os.makedirs(folder, exist_ok=True)
            with open(os.path.join(folder, 'settings.conf'), 'w') as handle:
                handle.write('[UI]\nLanguage=%s\n' % saved)
        dump = os.path.join(self.home, 'lang.json')
        if os.path.exists(dump):
            os.unlink(dump)
        e = self.env(EXPLORERQT_FD_TEST_LANGDUMP=dump, EXPLORERQT_FD_TEST_QMDIR=str(BINARY.parent), LC_ALL='C.UTF-8', LANG='C.UTF-8')
        for key in ('EXPLORERQT_LANG', 'LANGUAGE', 'LC_MESSAGES'):
            e.pop(key, None)
        e.update(env or {})
        r = subprocess.run([str(BINARY), *before, '--file-dialog', *arguments], env=e, text=True, capture_output=True, timeout=30, check=False)
        self.assertEqual(r.returncode, 1, r.stderr)
        with open(dump) as handle:
            return json.load(handle)

    def tree(self, root):
        out = {}
        for base, dirs, files in os.walk(root):
            for name in dirs + files:
                p = os.path.join(base, name)
                st = os.lstat(p)
                out[os.path.relpath(p, root)] = (st.st_mode, st.st_size, st.st_mtime_ns)
        return out

    def test_the_saved_language_of_the_profile_is_the_dialogs_language(self):
        got = self.lang(saved='de')
        self.assertEqual((got['choice'], got['locale'], got['title'], got['videos']), ('de', 'de', 'Öffnen', 'Videos'), got)
        self.assertEqual(self.lang(saved='pt-br')['title'], 'Abrir')   # the source language of the strings
        self.assertEqual(self.lang(saved='en')['title'], 'Open')
        self.assertEqual(self.lang(saved='de', arguments=['save'])['title'], 'Speichern unter')

    def test_without_a_saved_language_the_dialog_is_english_whatever_the_desktop_locale(self):
        # Owner's decision: English until the user chooses another language. A desktop in pt_BR / de_DE (LC_ALL, LANG, LANGUAGE) changes nothing here: the
        # title, the locale Qt formats with and the GIO / libc messages of the process (g_dgettext "glib20") are all English.
        for locale in ('pt_BR.UTF-8', 'de_DE.UTF-8', 'fr_FR.UTF-8', 'C.UTF-8', 'POSIX', 'xx_XX.UTF-8'):
            with self.subTest(locale=locale):
                got = self.lang(env={'LC_ALL': locale, 'LANG': locale, 'LANGUAGE': locale.split('.')[0]})
                self.assertEqual((got['choice'], got['locale'], got['title']), ('en', 'en', 'Open'), got)
                self.assertTrue(got['qlocale'].startswith('en'), got)
                self.assertEqual((got['messages'], got['glibMessage'], got['libcMessage']), ('C', "Error opening directory '%s': %s", 'Permission denied'), got)
        self.assertEqual(self.lang(env={'LC_ALL': 'pt_BR.UTF-8'}, arguments=['save'])['title'], 'Save As')

    def test_an_explicit_portuguese_choice_still_translates_the_dialog_and_the_gio_messages(self):
        got = self.lang(saved='pt_BR', env={'LC_ALL': 'C.UTF-8', 'LANG': 'C.UTF-8'})
        self.assertEqual((got['choice'], got['locale'], got['title']), ('pt_BR', 'pt_BR', 'Abrir'), got)
        if subprocess.run(['locale', '-a'], text=True, capture_output=True).stdout.lower().count('pt_br.utf'):   # a machine that has the locale
            self.assertTrue(got['messages'].startswith('pt_BR'), got)
            self.assertNotEqual(got['libcMessage'], 'Permission denied', got)   # strerror() follows the chosen language too
        # "system" is a choice too: it follows the desktop
        got = self.lang(saved='system', env={'LC_ALL': 'pt_BR.UTF-8', 'LANG': 'pt_BR.UTF-8'})
        self.assertEqual((got['choice'], got['locale'], got['title']), ('system', 'pt_BR', 'Abrir'), got)

    def test_the_environment_beats_the_saved_language_and_system_follows_the_desktop(self):
        self.assertEqual(self.lang(saved='pt_BR', env={'EXPLORERQT_LANG': 'de'})['title'], 'Öffnen')
        got = self.lang(saved='system', env={'LC_ALL': 'de_DE.UTF-8'})
        self.assertEqual((got['choice'], got['title']), ('system', 'Öffnen'), got)
        self.assertEqual(self.lang(saved='zz_ZZ')['locale'], 'en')   # saved, but no catalogue (any more): English, like the main window

    def test_the_profile_of_the_command_line_is_the_one_read(self):
        self.lang(saved='pt_BR', profile='default')
        self.lang(saved='de', profile='work')
        self.assertEqual(self.lang(before=['--profile', 'work'])['title'], 'Öffnen')
        self.assertEqual(self.lang(before=['-p', 'work'])['title'], 'Öffnen')
        self.assertEqual(self.lang(before=['--profile=work'])['title'], 'Öffnen')
        self.assertEqual(self.lang()['title'], 'Abrir')
        self.assertEqual(self.lang(before=['--profile', '../work'])['title'], 'Abrir')   # an unsafe name is the default profile, as in the app
        self.assertEqual(self.lang(before=['--profile', 'missing'])['locale'], 'en')   # no file in that profile: nothing saved -> English

    def test_reading_the_language_writes_nothing_and_creates_nothing(self):
        before = self.tree(self.cfg['cfg'])
        self.lang()   # no profile at all
        self.assertEqual(self.tree(self.cfg['cfg']), before)
        self.assertFalse(os.path.exists(os.path.join(self.cfg['cfg'], 'explorerqt')))
        self.lang(saved='de')
        settings = os.path.join(self.cfg['cfg'], 'explorerqt', 'default', 'settings.conf')
        before = self.tree(self.cfg['cfg'])
        with open(settings, 'rb') as handle:
            content = handle.read()
        for _ in range(2):
            self.lang()
        self.assertEqual(self.tree(self.cfg['cfg']), before)
        with open(settings, 'rb') as handle:
            self.assertEqual(handle.read(), content)
        self.assertEqual(sorted(os.listdir(os.path.join(self.cfg['cfg'], 'explorerqt'))), ['default'])
        # a settings.conf that is not a regular file (a fifo would block a reader, a folder cannot be read) is nothing saved
        os.unlink(settings)
        os.mkfifo(settings)
        self.assertEqual(self.lang()['locale'], 'en')
        os.unlink(settings)
        os.mkdir(settings)
        self.assertEqual(self.lang()['locale'], 'en')

    def test_resolving_the_language_never_registers_the_service(self):
        # the language is resolved after the QApplication and before any window: nobody owns org.grekto.ExplorerQt while the process is alive
        dump = os.path.join(self.home, 'lang.json')
        self.lang(saved='de')
        os.unlink(dump)
        env = self.env(EXPLORERQT_FD_TEST_LANGDUMP=dump, EXPLORERQT_FD_TEST_LANGWAIT_MS='3000', EXPLORERQT_FD_TEST_QMDIR=str(BINARY.parent), LC_ALL='C.UTF-8')
        proc = subprocess.Popen([str(BINARY), '--file-dialog', 'open'], env=env, text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        self.addCleanup(RunningInstance.stop, proc)
        deadline = time.time() + 20
        while not os.path.exists(dump) and time.time() < deadline and proc.poll() is None:
            time.sleep(0.05)
        self.assertTrue(os.path.exists(dump), 'the process never resolved the language')
        time.sleep(0.3)
        self.assertIsNone(proc.poll(), 'the process should still be waiting')
        owned = self.bus(env, 'NameHasOwner', self.SERVICE)
        self.assertEqual(owned.returncode, 0, owned.stderr)
        self.assertIn('false', owned.stdout, 'the dialog process registered the single-instance service')
        proc.communicate(timeout=15)
        self.assertEqual(proc.returncode, 1)

    def test_a_running_primary_instance_is_not_contacted_and_nothing_is_written(self):
        with tempfile.TemporaryDirectory(prefix='fd-primary-') as phome:
            penv = dict(os.environ, QT_QPA_PLATFORM='offscreen', HOME=phome, XDG_CONFIG_HOME=phome + '/cfg',
                        XDG_CACHE_HOME=phome + '/cache', XDG_DATA_HOME=phome + '/data')
            primary = subprocess.Popen([str(BINARY), '-n', phome], env=penv, text=True, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
            self.addCleanup(RunningInstance.stop, primary)
            deadline = time.time() + 15
            while time.time() < deadline:
                if subprocess.run(['gdbus', 'introspect', '--session', '--dest', self.SERVICE, '--object-path', '/Application'],
                                  capture_output=True, env=penv).returncode == 0:
                    break
                time.sleep(0.2)
            else:
                self.fail('primary instance never registered on D-Bus')
            owner = self.bus(penv, 'GetNameOwner', self.SERVICE).stdout
            pid = self.bus(penv, 'GetConnectionUnixProcessID', self.SERVICE).stdout
            r = self.fd(['open'], script={'action': 'cancel'})
            self.assertEqual((r.returncode, r.stdout), (1, ''), r.stderr)   # the dialog answered by itself: it was not forwarded to the primary
            self.assertIsNone(primary.poll(), 'the primary instance died')
            self.assertEqual(self.bus(penv, 'GetNameOwner', self.SERVICE).stdout, owner)
            self.assertEqual(self.bus(penv, 'GetConnectionUnixProcessID', self.SERVICE).stdout, pid)
            self.assertEqual(os.listdir(self.cfg['cfg']) + os.listdir(self.cfg['data']) + os.listdir(self.cfg['cache']), [],
                             'the dialog wrote to the profile / data / cache folders')
            self.assertEqual(sorted(os.listdir(self.home)), ['cache', 'cfg', 'data'])


if __name__ == '__main__':
    unittest.main(verbosity=2)
