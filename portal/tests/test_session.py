#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
"""explorerqt-portal in a COMPLETE private session: dbus-daemon (own config and service dir), the real xdg-desktop-portal 1.20 (-v), a FAKE
reference (gtk) backend, the backend under test, and a FAKE `explorerqt --file-dialog` (fake_dialog.py) as the dialog. Run through
run_portal_tests.py (private user+mount namespace)."""
import json, os, re, signal, subprocess, sys, tempfile, time, unittest, urllib.parse

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from portal_harness import (Sandbox, portal_bin, wait_dead, process_alive, BUS_NAME, GTK_NAME, FAKE_DIALOG, PYTHON, REPO, SYSTEM_XDP)

ROOT = os.environ.get('PORTAL_TEST_ROOT')
XDP = os.path.join(ROOT, 'xdp') if ROOT else None
MIN = 0.150
USER_CONF = '[preferred]\ndefault=xapp;gtk;\norg.freedesktop.impl.portal.Secret=gnome-keyring;\norg.freedesktop.impl.portal.FileChooser=explorerqt;gtk;\n'
GTK_URI = 'file:///tmp/gtk-fake/from-gtk.txt'
MUTATION = os.environ.get('EXPLORERQT_PORTAL_MUTATE', '')


def V(GLib, sig, val):
    return GLib.Variant(sig, val)


@unittest.skipUnless(ROOT, 'run through run_portal_tests.py (private namespace)')
class Base(unittest.TestCase):
    counter = 0

    def setUp(self):
        self.sb = None

    def new(self, conf=USER_CONF, gtk=True, gtk_mode='ok', backend='direct', dialog='ok', files=None, display=':99', env_extra=None, portal=True,
            installed=True, service_env=None, desktop='X-Cinnamon', gtk_env=None):
        Base.counter += 1
        name = 't%d' % Base.counter      # short: the bus socket path must stay under 107 bytes
        self.sb = sb = Sandbox(ROOT, name, desktop=desktop, installed=installed, xdp_mount=XDP, service_exec_env=service_env)
        self.addCleanup(sb.close)
        sb.set_dialog(dialog, files if files is not None else ['/tmp/fake-dialog/chosen.txt'])
        if conf is not None:
            os.makedirs(os.path.join(sb.env['XDG_CONFIG_HOME'], 'xdg-desktop-portal'))
            with open(os.path.join(sb.env['XDG_CONFIG_HOME'], 'xdg-desktop-portal', 'portals.conf'), 'w') as f:
                f.write(conf)
        if gtk:
            sb.start_fake_gtk(gtk_mode, GTK_URI, env_extra=gtk_env)
        if backend == 'direct':
            sb.start_backend(env_extra, display=display)
        if portal:
            sb.start_portal()
        return sb

    def opts(self, **kw):
        GLib = self.sb.GLib
        out = {}
        for k, v in kw.items():
            out[k] = v if isinstance(v, GLib.Variant) else GLib.Variant({bool: 'b', str: 's', bytes: 'ay'}[type(v)], v)
        return out

    def argv(self, i=-1):
        calls = self.sb.dialog_calls()
        self.assertTrue(calls, 'the dialog was never run; backend log:\n' + self.sb.backend_stderr())
        return calls[i]['argv']

    def opt(self, argv, name):
        return argv[argv.index(name) + 1] if name in argv else None

    def ok_call(self, **kw):
        c = self.sb.call(**kw).wait()
        self.assertIsNotNone(c.response, 'no Response; backend log:\n' + self.sb.backend_stderr())
        return c


class RouteTests(Base):
    def test_gio_open_file_full_route_with_every_option_mapped(self):
        sb = self.new(files=['/home/u/Docs/a b.txt'])
        GLib = sb.GLib
        flt = [('Texto', [(0, '*.txt'), (0, '*.[mM][dD]')]), ('Imagens', [(1, 'image/png'), (0, '*.jpg')])]
        o = self.opts(accept_label='Escolher', modal=True, multiple=False,
                      filters=GLib.Variant('a(sa(us))', flt), current_filter=GLib.Variant('(sa(us))', flt[1]),
                      current_folder=b'/home/u/Docs\0')
        c = self.ok_call(method='OpenFile', title='Abrir arquivo', options=o, parent='x11:0x4a00007')
        self.assertEqual(c.response, 0)
        self.assertEqual(c.results['uris'], ['file:///home/u/Docs/a%20b.txt'])
        a = self.argv()
        self.assertEqual(a[:2], ['--file-dialog', 'open'])
        self.assertEqual(self.opt(a, '--title'), 'Abrir arquivo')
        self.assertEqual(self.opt(a, '--dir'), '/home/u/Docs')
        self.assertEqual(self.opt(a, '--accept-label'), 'Escolher')
        self.assertEqual(a[-1], '--json')
        filters = self.opt(a, '--filter').split(';;')
        self.assertEqual(filters[0], 'Texto (*.txt *.[mM][dD])')
        self.assertTrue(filters[1].startswith('Imagens (*.png'), filters[1])   # MIME image/png -> its globs, then *.jpg
        self.assertIn('*.jpg', filters[1])
        self.assertEqual(self.opt(a, '--selected-filter'), filters[1])
        # the X11 parent window is passed (the dialog stays over it and is listed under the caller's taskbar button)
        self.assertEqual(self.opt(a, '--parent-xid'), str(0x4a00007))
        self.assertNotIn('--parent-window', a)
        # the answer's current_filter is mapped back to the portal's own structure
        self.assertEqual(c.results['current_filter'], ('Imagens', [(1, 'image/png'), (0, '*.jpg')]))
        self.assertEqual(c.results['choices'], [])
        self.assertEqual(self.sb.gtk_log() and [e for e in self.sb.gtk_log() if e['ev'] == 'call'], [], 'the reference backend was not involved')

    def test_current_filter_answer_follows_what_the_dialog_reports(self):
        sb = self.new(dialog='pick2')
        GLib = sb.GLib
        flt = [('A', [(0, '*.a')]), ('B', [(0, '*.b')])]
        c = self.ok_call(options=self.opts(filters=GLib.Variant('a(sa(us))', flt), current_filter=GLib.Variant('(sa(us))', flt[0])))
        self.assertEqual(c.results['current_filter'], ('B', [(0, '*.b')]))

    def test_save_file_maps_name_folder_and_current_file(self):
        sb = self.new(files=['/tmp/out/relatório final.txt'])
        c = self.ok_call(method='SaveFile', title='Salvar', options=self.opts(current_name='relatório.txt', current_folder=b'/tmp/out\0'))
        self.assertEqual(c.results['uris'], ['file:///tmp/out/relat%C3%B3rio%20final.txt'])
        a = self.argv()
        self.assertEqual(a[:2], ['--file-dialog', 'save'])
        self.assertEqual((self.opt(a, '--name'), self.opt(a, '--dir')), ('relatório.txt', '/tmp/out'))
        c = self.ok_call(method='SaveFile', options=self.opts(current_name='ignored.txt', current_file=b'/home/u/velho.txt\0', current_folder=b'/tmp\0'))
        a = self.argv()
        self.assertEqual((self.opt(a, '--name'), self.opt(a, '--dir')), ('velho.txt', '/home/u'), 'current_file wins, like the reference backend')

    def test_directory_and_multiple_modes(self):
        sb = self.new(files=['/tmp/dirpick'])
        self.ok_call(options=self.opts(directory=True))
        self.assertEqual(self.argv()[:2], ['--file-dialog', 'folder'])
        sb.set_dialog('ok', ['/tmp/a.txt', '/tmp/b c.txt'])
        c = self.ok_call(options=self.opts(multiple=True))
        self.assertEqual(self.argv()[:2], ['--file-dialog', 'open-multiple'])
        self.assertEqual(c.results['uris'], ['file:///tmp/a.txt', 'file:///tmp/b%20c.txt'])

    def test_only_an_x11_parent_window_is_passed(self):
        sb = self.new()
        self.ok_call(parent='x11:0x4a00007')
        self.assertEqual(self.opt(self.argv(), '--parent-xid'), str(0x4a00007))
        for parent in ('wayland:abc', '', 'x11:', 'x11:zz', 'x11:0', 'x11:1ffffffff'):   # not X11, none, or not a 32-bit window id: nothing to pass
            self.ok_call(parent=parent)
            self.assertNotIn('--parent-xid', self.argv(), parent)

    def test_the_parent_window_can_be_switched_off_in_a_test_build(self):
        sb = self.new(env_extra={'EXPLORERQT_PORTAL_PASS_PARENT': '0'})
        self.ok_call(parent='x11:0x4a00007')
        self.assertNotIn('--parent-xid', self.argv())

    def test_cancel_gives_response_1_with_empty_uris(self):
        self.new(dialog='cancel')
        c = self.ok_call()
        self.assertEqual((c.response, c.results.get('uris')), (1, []))

    def test_dialog_that_answers_not_accepted_is_a_cancel(self):
        sb = self.new(dialog='raw')
        sb.set_dialog('raw', raw=b'{"accepted":false,"files":[],"filter":""}\n')
        self.assertEqual(self.ok_call().response, 1)

    def test_the_package_files_alone_are_inert_without_the_opt_in(self):
        # explorerqt.portal + the .service are installed, but there is NO user portals.conf: the portal must keep using the reference backend
        sb = self.new(conf=None, backend=None)
        c = self.ok_call()
        self.assertEqual(c.results['uris'], [GTK_URI])
        self.assertIsNone(sb.name_owner(BUS_NAME), 'our backend must not even have been activated')
        self.assertEqual(sb.dialog_calls(), [])
        self.assertIn('Using gtk.portal for org.freedesktop.impl.portal.FileChooser', open(os.path.join(sb.root, 'logs', 'xdp.log')).read())

    def test_activation_by_the_bus_without_display_in_the_environment(self):
        # the bus daemon that starts the backend has no DISPLAY (measured): it must come from `systemctl --user show-environment`
        base = os.path.join(ROOT, 'systemctl-fake')
        os.makedirs(base, exist_ok=True)
        fake = os.path.join(base, 'systemctl')
        with open(fake, 'w') as f:
            f.write('#!/bin/sh\n[ "$1 $2" = "--user show-environment" ] || exit 1\nprintf "LANG=C\\nDISPLAY=:77\\nXAUTHORITY=/home/x/.Xauthority\\nXDG_SESSION_TYPE=x11\\n"\n')
        os.chmod(fake, 0o755)
        sb = self.new(backend=None, service_env={'EXPLORERQT_PORTAL_SYSTEMCTL': fake, 'DISPLAY': None})
        c = self.ok_call()
        self.assertEqual(c.response, 0)
        env = sb.dialog_calls()[-1]['env']
        self.assertEqual((env['DISPLAY'], env['XAUTHORITY']), (':77', '/home/x/.Xauthority'))
        self.assertTrue(sb.name_owner(BUS_NAME), 'activated by the bus (the portal itself starts it when it starts)')

    def test_search_order_of_the_module_equals_the_one_the_real_portal_logs(self):
        sb = self.new(conf=None, backend=None, desktop='Foo:X-Cinnamon:Bar', gtk=False)
        log = open(os.path.join(sb.root, 'logs', 'xdp.log')).read()
        seen = re.findall(r"Looking for portals configuration in '([^']*)'", log)
        env = dict(sb.env)
        out = json.loads(subprocess.run([portal_bin(), '--status', '--json'], env=env, capture_output=True, text=True).stdout)
        mine = out['searchOrder']
        self.assertTrue(seen, log[-2000:])
        # the real portal also lists its compiled-in /usr/local/share etc. entries that depend on its own XDG defaults: compare the common prefix
        # (user config home, XDG_CONFIG_DIRS, /etc) and the user data home; they must be the same sequence in the same order
        def keep(lst):
            r = sb.root
            return [p for p in lst if p.startswith(r + '/') or p.startswith('/etc/') or p.startswith('/usr/share/xdg-desktop-portal/')]
        # the portal stops at the first file it finds: its log is a PREFIX of the full order, and the file it ends on is the effective one
        seen, mine = keep(seen), keep(mine)
        self.assertEqual(seen, mine[:len(seen)])
        used = re.findall(r"Using portal configuration file '([^']*)'", log)
        self.assertEqual(used, [seen[-1]])
        self.assertEqual(out['effective'], seen[-1])


class ProfileTests(Base):
    """The dialog opened for OTHER applications must read the settings.conf of the profile the user's explorer runs with (icon theme, light/dark,
    language). The app records that profile's name in the opt-in record (Preferences > Ativar); the backend reads it at every request, read only,
    and puts `--profile NAME` in front of `--file-dialog`. Anything that is not a plain profile name is never passed."""

    def record(self, sb, profile=None, raw_profile=None):
        d = os.path.join(sb.env['XDG_STATE_HOME'], 'explorerqt', 'portal-optin')
        os.makedirs(d, exist_ok=True)
        rec = {'version': 1, 'target': os.path.join(sb.env['XDG_CONFIG_HOME'], 'xdg-desktop-portal', 'portals.conf'), 'existedBefore': False,
               'createdDir': False, 'originalSha': '', 'writtenSha': '0' * 64, 'baseSource': '', 'baseSha': '', 'originalPerms': 0,
               'when': '2026-12-01T00:00:00Z'}
        if profile is not None:
            rec['profile'] = profile
        if raw_profile is not None:
            rec['profile'] = raw_profile
        with open(os.path.join(d, 'state.json'), 'w') as f:
            json.dump(rec, f)

    def test_the_recorded_profile_goes_in_front_of_file_dialog(self):
        sb = self.new()
        self.record(sb, 'visual-preview')
        self.assertEqual(self.ok_call().response, 0)
        a = self.argv()
        self.assertEqual(a[:4], ['--profile', 'visual-preview', '--file-dialog', 'open'], a)
        self.assertEqual(sb.dialog_calls()[-1]['profile'], 'visual-preview')
        self.assertEqual(a[-1], '--json')
        self.assertEqual(a.count('--profile'), 1)

    def test_no_record_or_a_record_without_profile_is_the_default_profile_as_before(self):
        sb = self.new()
        self.assertEqual(self.ok_call().response, 0)
        self.assertEqual(self.argv()[:2], ['--file-dialog', 'open'])          # no record at all
        self.record(sb)                                                       # the record of a version that did not record the profile
        self.assertEqual(self.ok_call().response, 0)
        self.assertEqual(self.argv()[:2], ['--file-dialog', 'open'])
        self.assertIsNone(sb.dialog_calls()[-1]['profile'])

    def test_a_profile_that_is_not_a_plain_name_is_never_passed(self):
        sb = self.new()
        bad = ['../x', 'a b', 'x\n', '\nx', '--file-dialog', 'a/b', '..', '.', 'x' * 65, 'é', 'a.b', '', '-style', 'x\r', 'a;b', '$(id)', 'a\u202eb']
        for name in bad:
            self.record(sb, raw_profile=name)
            self.assertEqual(self.ok_call().response, 0, repr(name))
            a = self.argv()
            self.assertNotIn('--profile', a, 'unsafe profile %r reached the dialog: %r' % (name, a))
            self.assertEqual(a[:2], ['--file-dialog', 'open'], repr(name))
        for value in (5, ['a'], None, {'a': 1}, True):
            self.record(sb, raw_profile=value)
            self.assertEqual(self.ok_call().response, 0)
            self.assertNotIn('--profile', self.argv(), repr(value))

    def test_a_garbled_or_special_record_is_the_default_profile_and_never_blocks(self):
        sb = self.new()
        d = os.path.join(sb.env['XDG_STATE_HOME'], 'explorerqt', 'portal-optin')
        os.makedirs(d, exist_ok=True)
        path = os.path.join(d, 'state.json')
        for content in (b'not json', b'', b'[1,2]', b'{"profile": "visual-preview"}', b'\xff\xfe' * 10):   # the last two lack the fields of a valid record
            with open(path, 'wb') as f:
                f.write(content)
            self.assertEqual(self.ok_call().response, 0)
            self.assertNotIn('--profile', self.argv(), content)
        os.remove(path)
        os.mkfifo(path, 0o600)                    # a FIFO where the record should be: the backend must not wait for a writer
        t0 = time.monotonic()
        self.assertEqual(self.ok_call().response, 0)
        self.assertLess(time.monotonic() - t0, 3)
        self.assertNotIn('--profile', self.argv())

    def test_a_change_of_the_record_takes_effect_at_the_next_dialog_without_restarting_anything(self):
        sb = self.new()
        pid = sb.name_pid(BUS_NAME)
        self.ok_call()
        self.assertNotIn('--profile', self.argv())
        self.record(sb, 'visual-preview')                       # "Usar o perfil atual" in Preferences: only the record changes
        self.ok_call()
        self.assertEqual(self.argv()[:2], ['--profile', 'visual-preview'])
        self.record(sb, 'other_profile')
        self.ok_call()
        self.assertEqual(self.argv()[:2], ['--profile', 'other_profile'])
        self.record(sb)                                          # back to none
        self.ok_call()
        self.assertEqual(self.argv()[:2], ['--file-dialog', 'open'])
        self.assertEqual(sb.name_pid(BUS_NAME), pid, 'the backend was not restarted')

    def test_save_and_folder_modes_carry_the_profile_too(self):
        sb = self.new()
        self.record(sb, 'visual-preview')
        self.assertEqual(self.ok_call(method='SaveFile', title='Salvar', options=self.opts(current_name='a.txt')).response, 0)
        self.assertEqual(self.argv()[:4], ['--profile', 'visual-preview', '--file-dialog', 'save'])
        self.assertEqual(self.ok_call(options=self.opts(directory=True)).response, 0)
        self.assertEqual(self.argv()[:4], ['--profile', 'visual-preview', '--file-dialog', 'folder'])

    def test_the_dialog_gets_the_home_and_xdg_directories_of_the_backend_when_the_bus_activates_it(self):
        # the config (settings.conf of the profile) and the data (the Windows icon cache) are found through these: a child that lost them would silently
        # read ANOTHER user's / the default location and show the Fluent icons
        sb = self.new(backend=None)
        self.record(sb, 'visual-preview')
        self.assertEqual(self.ok_call().response, 0)
        self.assertTrue(sb.name_owner(BUS_NAME), 'activated by the bus')
        env = sb.dialog_calls()[-1]['env']
        for k in ('HOME', 'XDG_CONFIG_HOME', 'XDG_DATA_HOME', 'XDG_CACHE_HOME', 'XDG_STATE_HOME', 'XDG_RUNTIME_DIR', 'XDG_DATA_DIRS'):
            self.assertEqual(env[k], sb.env[k], k)
        self.assertEqual(sb.dialog_calls()[-1]['profile'], 'visual-preview')   # the activated backend found the record through ITS environment


class RememberKeyTests(Base):
    """The dialog remembers its size, the pane and the columns PER ASKING APPLICATION: the backend turns the `app_id` the portal sends with OpenFile / SaveFile
    into `--remember-key`. A hostile or odd id never reaches the CLI's argv: it becomes "portal"."""

    def direct(self, sb, app_id, method='OpenFile', token='k', options=None):
        GLib, Gio = sb.GLib, sb.Gio
        r = sb.conn.call_sync(BUS_NAME, '/org/freedesktop/portal/desktop', 'org.freedesktop.impl.portal.FileChooser', method,
                              GLib.Variant('(osssa{sv})', ('/org/freedesktop/portal/desktop/request/x/%s' % token, app_id, '', 't', options or {})),
                              GLib.VariantType('(ua{sv})'), Gio.DBusCallFlags.NONE, 15000, None)
        return r.unpack()

    def key(self, i=-1):
        a = self.argv(i)
        self.assertEqual(a.count('--remember-key'), 1, a)
        return self.opt(a, '--remember-key')

    def test_the_app_id_of_the_client_becomes_the_remember_key(self):
        sb = self.new(portal=False)
        for n, app in enumerate(('com.google.Chrome', 'org.mozilla.firefox', 'io.github.some_app-2', 'a', 'A' * 80)):
            resp, _ = self.direct(sb, app, token='k%d' % n)
            self.assertEqual(resp, 0)
            a = self.argv()
            self.assertEqual(self.key(), app)
            self.assertEqual(a[a.index('--file-dialog') + 2:a.index('--file-dialog') + 4], ['--remember-key', app], a)   # right after the mode
        self.direct(sb, 'com.google.Chrome', method='SaveFile', token='s1')
        self.assertEqual((self.argv()[:2], self.key()), (['--file-dialog', 'save'], 'com.google.Chrome'))
        self.direct(sb, 'com.google.Chrome', token='d1', options={'directory': sb.GLib.Variant('b', True)})
        self.assertEqual((self.argv()[:2], self.key()), (['--file-dialog', 'folder'], 'com.google.Chrome'))

    def test_the_key_comes_with_the_recorded_profile(self):
        sb = self.new(portal=False)
        ProfileTests.record(self, sb, 'visual-preview')
        self.direct(sb, 'com.google.Chrome')
        a = self.argv()
        self.assertEqual(a[:5], ['--profile', 'visual-preview', '--file-dialog', 'open', '--remember-key'], a)
        self.assertEqual(a[5], 'com.google.Chrome')

    def test_a_host_application_without_an_app_id_gets_the_key_portal(self):
        sb = self.new(portal=False)
        self.direct(sb, '')
        self.assertEqual(self.key(), 'portal')
        sb2 = self.new()
        self.assertEqual(self.ok_call().response, 0)    # through xdg-desktop-portal: a process that is not in a sandbox has no app id (or one the portal derived)
        self.assertRegex(self.key(), r'\A(portal|[A-Za-z0-9][A-Za-z0-9._-]{0,79})\Z')

    def test_a_hostile_app_id_is_never_passed_it_becomes_portal(self):
        sb = self.new(portal=False)
        hostile = ['../x', '../../etc/passwd', 'a b', 'a\nb', 'a\tb', 'x' * 81, 'x' * 5000, '-x', '--json', '.hidden', '.', '..', '\u00e9', 'a/b', '/abs', 'a\\b',
                   'a;b', 'a$(x)', ' lead', 'trail ', '{curly}', 'a:b', '\u202ertl', '\U0001f600']
        for n, app in enumerate(hostile):
            resp, _ = self.direct(sb, app, token='h%d' % n)
            self.assertEqual(resp, 0, repr(app))
            a = self.argv()
            self.assertEqual(self.key(), 'portal', repr(app))
            self.assertEqual(a.count('--file-dialog'), 1, a)
            if app != '--json':
                self.assertNotIn(app, a, 'the hostile id reached argv')


class TimingTests(Base):
    """Qt 6.8 subscribes to Response only after it got the handle: no answer, of any kind, before 150 ms."""
    def assertSlow(self, c, what):
        self.assertIsNotNone(c.response, what + ': no response')
        self.assertGreaterEqual(c.t_response, MIN - 0.001, '%s answered after only %.0f ms' % (what, c.t_response * 1000))

    def test_every_kind_of_answer_waits_at_least_150_ms(self):
        sb = self.new()
        for mode in ('ok', 'cancel'):
            sb.set_dialog(mode)
            self.assertSlow(self.ok_call(), mode)
        for mode in ('exit2', 'crash', 'garbage'):         # delegated to the reference backend, which answers instantly
            sb.set_dialog(mode)
            c = self.ok_call()
            self.assertEqual(c.results['uris'], [GTK_URI], mode)
            self.assertSlow(c, 'delegated after ' + mode)

    def test_error_paths_also_wait(self):
        sb = self.new(gtk=False)                           # nothing to delegate to: cancel
        sb.set_dialog('crash')
        c = self.ok_call()
        self.assertEqual(c.response, 1)
        self.assertSlow(c, 'cancel without a reference backend')

    def test_the_answer_is_not_later_than_needed_when_the_dialog_is_slow(self):
        sb = self.new(dialog='slow:0.5')
        c = self.ok_call()
        self.assertEqual(c.response, 0)
        self.assertGreaterEqual(c.t_response, 0.5)
        self.assertLess(c.t_response, 1.2, 'no extra delay beyond the dialog itself')


class SafeFailureTests(Base):
    def delegated(self, c):
        self.assertEqual(c.response, 0, self.sb.backend_stderr())
        self.assertEqual(c.results['uris'], [GTK_URI])

    def gtk_calls(self):
        return [e for e in self.sb.gtk_log() if e['ev'] == 'call']

    def test_missing_dialog_binary_delegates_to_the_reference_backend_with_the_same_arguments(self):
        sb = self.new(env_extra={'EXPLORERQT_PORTAL_DIALOG': '/nonexistent/explorerqt'})
        GLib = sb.GLib
        flt = [('Texto', [(0, '*.txt')])]
        c = self.ok_call(title='T', options=self.opts(accept_label='X', multiple=True, filters=GLib.Variant('a(sa(us))', flt),
                                                       current_filter=GLib.Variant('(sa(us))', flt[0]), current_folder=b'/tmp\0'), parent='x11:0x1')
        self.delegated(c)
        g = self.gtk_calls()
        self.assertEqual(len(g), 1)
        self.assertEqual((g[0]['method'], g[0]['title'], g[0]['parent_window']), ('OpenFile', 'T', 'x11:0x1'))
        self.assertEqual(g[0]['options']['accept_label'], 'X')
        self.assertEqual(g[0]['options']['filters'], [['Texto', [[0, '*.txt']]]])
        self.assertEqual(g[0]['options']['current_filter'], ['Texto', [[0, '*.txt']]])
        self.assertTrue(g[0]['options']['multiple'])
        self.assertIn('dialog-missing', sb.backend_stderr())

    def test_dialog_failures_each_delegate(self):
        sb = self.new()
        for mode, reason in (('crash', 'dialog-crashed'), ('exit2', 'dialog-exit-2'), ('garbage', 'bad-output'), ('empty', 'bad-output'), ('big', 'output-too-big')):
            sb.set_dialog(mode)
            n = len(self.gtk_calls())
            c = self.ok_call()
            self.delegated(c)
            self.assertEqual(len(self.gtk_calls()), n + 1, mode)
        self.assertIn('dialog-crashed', sb.backend_stderr())
        self.assertIn('output-too-big', sb.backend_stderr())

    def test_save_file_is_delegated_with_its_own_method(self):
        sb = self.new(env_extra={'EXPLORERQT_PORTAL_DIALOG': '/nonexistent'})
        c = self.ok_call(method='SaveFile', options=self.opts(current_name='x.txt'))
        self.delegated(c)
        self.assertEqual(self.gtk_calls()[0]['method'], 'SaveFile')
        self.assertEqual(self.gtk_calls()[0]['options']['current_name'], 'x.txt')

    def test_save_files_and_choices_go_to_the_reference_backend(self):
        sb = self.new()
        GLib = sb.GLib
        c = self.ok_call(method='SaveFiles', options=self.opts(files=GLib.Variant('aay', [b'a.txt\0', b'b.txt\0']), current_folder=b'/tmp\0'))
        self.delegated(c)
        self.assertEqual(self.gtk_calls()[-1]['method'], 'SaveFiles')
        choices = GLib.Variant('a(ssa(ss)s)', [('enc', 'Codificação', [('utf8', 'UTF-8'), ('l1', 'Latin-1')], 'utf8')])
        c = self.ok_call(options=self.opts(choices=choices))
        self.delegated(c)
        self.assertEqual(self.gtk_calls()[-1]['options']['choices'], [['enc', 'Codificação', [['utf8', 'UTF-8'], ['l1', 'Latin-1']], 'utf8']])
        self.assertEqual(sb.dialog_calls(), [], 'our dialog was never shown for those two')
        # an EMPTY choices array is nothing to show: ours handles it
        c = self.ok_call(options=self.opts(choices=GLib.Variant('a(ssa(ss)s)', [])))
        self.assertEqual(c.results['uris'], ['file:///tmp/fake-dialog/chosen.txt'])

    def test_reference_backend_absent_too_means_cancel_never_silence(self):
        sb = self.new(gtk=False, env_extra={'EXPLORERQT_PORTAL_DIALOG': '/nonexistent'})
        c = self.ok_call()
        self.assertEqual((c.response, c.results['uris']), (1, []))
        self.assertIn('delegation-failed', sb.backend_stderr())

    def test_reference_backend_that_fails_means_cancel(self):
        sb = self.new(gtk_mode='dbuserror', env_extra={'EXPLORERQT_PORTAL_DIALOG': '/nonexistent'})
        self.assertEqual(self.ok_call().response, 1)

    def test_answer_of_the_reference_backend_is_passed_on_as_is(self):
        sb = self.new(gtk_mode='cancel', env_extra={'EXPLORERQT_PORTAL_DIALOG': '/nonexistent'})
        self.assertEqual(self.ok_call().response, 1)
        sb.set_gtk_mode('other')
        self.assertEqual(self.ok_call().response, 2)

    def test_hung_dialog_is_cancelled_by_the_deadline_and_killed(self):
        sb = self.new(dialog='hang', env_extra={'EXPLORERQT_PORTAL_MAX_DIALOG_MS': '1200'})
        c = self.sb.call().wait(8)
        self.assertEqual(c.response, 1)
        self.assertGreaterEqual(c.t_response, 1.1)
        self.assertLess(c.t_response, 4)
        self.assertTrue(wait_dead(sb.dialog_pids()[-1], 3), 'the hung dialog was left running')


class DisplayTests(Base):
    def fake_systemctl(self, body):
        d = os.path.join(self.sb.root, 'bin')
        p = os.path.join(d, 'systemctl')
        with open(p, 'w') as f:
            f.write('#!/bin/sh\n' + body)
        os.chmod(p, 0o755)
        return p

    def test_display_from_the_backends_own_environment_and_clean_child_env(self):
        self.new(display=':55', env_extra={'XAUTHORITY': '/home/x/.Xauthority', 'QT_QPA_PLATFORMTHEME': 'xdgdesktopportal', 'GTK_USE_PORTAL': '1',
                                           'QT_PLUGIN_PATH': '/foreign'})
        self.ok_call()
        env = self.sb.dialog_calls()[-1]['env']
        self.assertEqual((env['DISPLAY'], env['XAUTHORITY']), (':55', '/home/x/.Xauthority'))
        # the child must not send its own pickers back to the portal (that is us), nor load a foreign Qt
        self.assertIsNone(env['QT_QPA_PLATFORMTHEME'])
        self.assertIsNone(env['GTK_USE_PORTAL'])
        self.assertIsNone(env['QT_PLUGIN_PATH'])

    def test_without_display_it_asks_the_user_systemd_manager_first(self):
        sb = self.new(display=None, gtk_env={'DISPLAY': ':66'})
        sc = self.fake_systemctl('printf "DISPLAY=:77\\nXAUTHORITY=/x/.Xauthority\\n"\n')
        sb.stop_proc(sb.backend)
        sb.start_backend({'EXPLORERQT_PORTAL_SYSTEMCTL': sc}, display=None)
        self.ok_call()
        self.assertEqual(sb.dialog_calls()[-1]['env']['DISPLAY'], ':77')

    def test_without_display_and_without_systemd_it_reads_the_reference_backends_environment(self):
        sb = self.new(display=None, gtk_env={'DISPLAY': ':66', 'XAUTHORITY': '/gtk/.Xauthority'})
        sb.stop_proc(sb.backend)
        sb.start_backend({'EXPLORERQT_PORTAL_SYSTEMCTL': '/bin/false'}, display=None)
        c = self.ok_call()
        env = sb.dialog_calls()[-1]['env']
        self.assertEqual((env['DISPLAY'], env['XAUTHORITY']), (':66', '/gtk/.Xauthority'))
        self.assertEqual(c.results['uris'], ['file:///tmp/fake-dialog/chosen.txt'])

    def test_no_display_anywhere_delegates(self):
        sb = self.new(display=None)
        sb.stop_proc(sb.backend)
        sb.start_backend({'EXPLORERQT_PORTAL_SYSTEMCTL': '/bin/false'}, display=None)
        c = self.ok_call()
        self.assertEqual(c.results['uris'], [GTK_URI])
        self.assertEqual(sb.dialog_calls(), [])
        self.assertIn('no-display', sb.backend_stderr())

    def test_hostile_display_values_are_not_passed_on(self):
        sb = self.new(display=None)
        sb.stop_proc(sb.backend)
        sc = self.fake_systemctl('printf "DISPLAY=:0; touch /tmp/pwned\\nXAUTHORITY=relative\\n"\n')
        sb.start_backend({'EXPLORERQT_PORTAL_SYSTEMCTL': sc}, display=None)
        c = self.ok_call()
        self.assertEqual(c.results['uris'], [GTK_URI], 'an invalid DISPLAY counts as none')
        self.assertEqual(sb.dialog_calls(), [])


class CloseAndLimitTests(Base):
    def test_request_close_terminates_the_child(self):
        sb = self.new(dialog='hang')
        c = sb.call()
        deadline = time.time() + 5
        while not sb.dialog_pids() and time.time() < deadline:
            time.sleep(0.05)
        pid = sb.dialog_pids()[-1]
        self.assertTrue(process_alive(pid))
        self.assertIsNone(c.close())
        self.assertTrue(wait_dead(pid, 3), 'Request.Close did not stop the dialog process')
        # and the service still works afterwards
        sb.set_dialog('ok')
        self.assertEqual(self.ok_call().response, 0)

    def test_close_escalates_to_sigkill_when_the_dialog_ignores_sigterm(self):
        sb = self.new(dialog='hang-noterm')
        c = sb.call()
        deadline = time.time() + 5
        while not sb.dialog_pids() and time.time() < deadline:
            time.sleep(0.05)
        pid = sb.dialog_pids()[-1]
        c.close()
        time.sleep(0.4)
        self.assertTrue(process_alive(pid), 'SIGTERM is ignored: still alive before the grace period ends')
        self.assertTrue(wait_dead(pid, 4), 'SIGKILL never came')

    def test_close_is_forwarded_to_the_reference_backend_when_delegated(self):
        sb = self.new(gtk_mode='hang', env_extra={'EXPLORERQT_PORTAL_DIALOG': '/nonexistent'})
        c = sb.call()
        deadline = time.time() + 5
        while not [e for e in sb.gtk_log() if e['ev'] == 'call'] and time.time() < deadline:
            time.sleep(0.05)
        self.assertTrue([e for e in sb.gtk_log() if e['ev'] == 'call'])
        self.assertIsNone(c.close())
        deadline = time.time() + 5
        while not [e for e in sb.gtk_log() if e['ev'] == 'Request.Close'] and time.time() < deadline:
            time.sleep(0.05)
        self.assertTrue([e for e in sb.gtk_log() if e['ev'] == 'Request.Close'], 'Close was not forwarded')

    def test_at_most_four_dialogs_at_once_one_per_handle(self):
        sb = self.new(dialog='hang')
        calls = [sb.call(title='d%d' % i) for i in range(4)]
        deadline = time.time() + 6
        while len(sb.dialog_pids()) < 4 and time.time() < deadline:
            time.sleep(0.05)
        self.assertEqual(len(sb.dialog_pids()), 4)
        fifth = sb.call(title='d5').wait(5)
        self.assertEqual(fifth.response, 2, 'the fifth concurrent dialog must be refused')
        self.assertGreaterEqual(fifth.t_response, MIN - 0.001, 'a refusal waits too')
        self.assertEqual(len(sb.dialog_pids()), 4, 'no fifth process')
        self.assertIn('too-many-dialogs', sb.backend_stderr())
        # closing one frees a slot
        calls[0].close()
        deadline = time.time() + 4
        while sum(1 for p in sb.dialog_pids() if not process_alive(p)) < 1 and time.time() < deadline:
            time.sleep(0.05)
        self.assertEqual(sum(1 for p in sb.dialog_pids() if not process_alive(p)), 1, 'exactly the closed request lost its dialog')
        sb.set_dialog('ok')
        again = self.ok_call()
        self.assertEqual(again.response, 0)
        for c in calls[1:]:
            c.close()
        for pid in sb.dialog_pids():
            self.assertTrue(wait_dead(pid, 3), 'a dialog survived its Close')

    def test_duplicate_handle_is_refused_directly_on_the_backend(self):
        sb = self.new(dialog='hang', portal=False)
        GLib, Gio = sb.GLib, sb.Gio
        def direct(token):
            return GLib.Variant('(osssa{sv})', ('/org/freedesktop/portal/desktop/request/x/%s' % token, '', '', 't', {}))
        pend = []
        for i in range(2):
            sb.conn.call(BUS_NAME, '/org/freedesktop/portal/desktop', 'org.freedesktop.impl.portal.FileChooser', 'OpenFile', direct('same'),
                         GLib.VariantType('(ua{sv})'), Gio.DBusCallFlags.NONE, 6000, None, lambda s, r, p=pend: p.append(s.call_finish(r).unpack()))
            time.sleep(0.4)
        deadline = time.time() + 4
        while not pend and time.time() < deadline:
            GLib.MainContext.default().iteration(False)
            time.sleep(0.01)
        self.assertEqual(pend[0][0], 2, 'the second call with the same handle is refused')
        self.assertEqual(len(sb.dialog_pids()), 1)
        sb.conn.call_sync(BUS_NAME, '/org/freedesktop/portal/desktop/request/x/same', 'org.freedesktop.impl.portal.Request', 'Close', None, None,
                          Gio.DBusCallFlags.NONE, 3000, None)


class SafetyTests(Base):
    def test_hostile_file_names_are_percent_encoded_and_round_trip(self):
        names = ['/tmp/a b.txt', '/tmp/q"uote\'.txt', '/tmp/hash#frag.txt', '/tmp/100%.txt', '/tmp/q?x=1&y=2.txt', '/tmp/new\nline.txt',
                 '/tmp/tab\there.txt', '/tmp/ção ✓.txt', '/tmp/[brackets] {braces} (parens).txt', '/tmp/back\\slash.txt', '/tmp/~tilde+plus;semi.txt',
                 '/tmp/' + 'é' * 100, '/', '/tmp/ ', '/tmp/-dash', '/tmp/%2F%00literal']
        sb = self.new(files=names)
        c = self.ok_call(options=self.opts(multiple=True))
        self.assertEqual(c.response, 0, sb.backend_stderr())
        uris = c.results['uris']
        self.assertEqual(len(uris), len(names))
        for u, n in zip(uris, names):
            self.assertRegex(u, r'^file:///[A-Za-z0-9._~/%-]*$')
            self.assertEqual(urllib.parse.unquote(u[len('file://'):], errors='strict'), n)
            self.assertEqual(sb.Gio.File.new_for_uri(u).get_path(), n)

    def test_unsafe_paths_from_the_dialog_are_refused_and_delegated(self):
        sb = self.new()
        bad = [['relative/path.txt'], ['/ok/but\u0000nul'], ['/tmp/\ufffdreplaced'], ['/tmp/\ud800lone'], ['/tmp/ok.txt', 'rel'], ['']]
        for files in bad:
            sb.set_dialog('raw', raw=(json.dumps({'accepted': True, 'files': files, 'filter': ''}, ensure_ascii=True) + '\n').encode())
            c = self.ok_call(options=self.opts(multiple=True))
            self.assertEqual(c.results['uris'], [GTK_URI], files)
        self.assertEqual(c.response, 0)
        self.assertIn('unsafe-path', sb.backend_stderr())

    def test_non_utf8_bytes_and_non_json_never_reach_the_app(self):
        sb = self.new()
        for raw in (b'{"accepted":true,"files":["/tmp/\xff\xfe.txt"],"filter":""}\n', b'\xff\xff', b'{"accepted":true,"files":"/tmp/x"}', b'[1,2]',
                    b'{"accepted":true,"files":["/a","/b"]}\n'):          # two files for a single-file request
            sb.set_dialog('raw', raw=raw)
            c = self.ok_call()
            self.assertEqual(c.results['uris'], [GTK_URI], raw)

    def test_only_file_uris_even_if_the_dialog_returns_urls(self):
        sb = self.new()
        sb.set_dialog('raw', raw=b'{"accepted":true,"files":["file:///etc/passwd"],"filter":""}\n')
        c = self.ok_call()
        self.assertEqual(c.results['uris'], [GTK_URI])
        sb.set_dialog('raw', raw=b'{"accepted":true,"files":["http://evil/x"],"filter":""}\n')
        self.assertEqual(self.ok_call().results['uris'], [GTK_URI])

    def test_titles_and_names_are_data_not_shell(self):
        marker = os.path.join(ROOT, 'pwned-%d' % os.getpid())
        evil = ['$(touch %s)' % marker, '`touch %s`' % marker, '; touch %s ;' % marker, "'; touch %s; '" % marker, '--json', '--file-dialog save']
        sb = self.new(env_extra={'EXPLORERQT_PORTAL_DIALOG': FAKE_DIALOG})
        for t in evil:
            self.ok_call(title=t, method='SaveFile', options=self.opts(current_name=t.replace('/', '_')))
            a = self.argv()
            self.assertEqual(a[a.index('--title') + 1], t.strip(), 'the title is one argv element, untouched')
            self.assertEqual(a.count('--file-dialog'), 1)
        self.assertFalse(os.path.exists(marker))

    def test_control_characters_and_overlong_text_in_titles_are_cleaned(self):
        sb = self.new()
        self.ok_call(title='a\nb\x1b[31m\u202ec' + 'x' * 2000)
        t = self.argv()[self.argv().index('--title') + 1]
        self.assertNotRegex(t, r'[\x00-\x1f\x7f\u202e]')
        self.assertLessEqual(len(t), 512)

    def test_names_that_are_not_one_path_component_are_dropped(self):
        sb = self.new()
        for name in ('../../etc/passwd', 'a/b', '..', '.', 'x' * 300):
            self.ok_call(method='SaveFile', options=self.opts(current_name=name))
            self.assertNotIn('--name', self.argv(), name)

    def test_non_utf8_current_folder_is_dropped(self):
        sb = self.new()
        self.ok_call(options=self.opts(current_folder=b'/tmp/\xff\xfe\0'))
        self.assertNotIn('--dir', self.argv())
        self.ok_call(options=self.opts(current_folder=b'relative\0'))
        self.assertNotIn('--dir', self.argv())

    def test_filter_text_cannot_inject_extra_filters(self):
        sb = self.new()
        GLib = sb.GLib
        flt = [('Evil);;Todos (*', [(0, '*.txt'), (0, '*.a b'), (0, '*.x;y'), (0, '*.ok')]), ('Vazio', [(1, 'application/x-nonexistent-type')])]
        self.ok_call(options=self.opts(filters=GLib.Variant('a(sa(us))', flt)))
        f = self.opt(self.argv(), '--filter')
        self.assertEqual(f.count(';;'), 0, f)
        self.assertEqual(f, 'Evil),,Todos (* (*.txt *.ok)')    # ';' -> ','; globs with blanks/semicolons dropped; the empty filter left out

    def test_no_history_or_recent_files_are_written(self):
        sb = self.new(files=['/tmp/fake-dialog/chosen.txt'])
        self.ok_call()
        for d in ('home', 'cfg', 'data', 'cache', 'state'):
            found = []
            for dp, dn, fn in os.walk(os.path.join(sb.root, d)):
                found += [os.path.join(dp, f) for f in fn]
            self.assertEqual([f for f in found if 'xbel' in f or 'recent' in f.lower() or 'history' in f.lower()], [], d)
        self.assertFalse(os.path.exists(os.path.join(sb.root, 'data', 'recently-used.xbel')))
        self.assertNotIn('chosen.txt', open(sb.backend_log).read(), 'file names are not logged either')


class HooksTests(Base):
    def test_a_release_build_ignores_every_test_switch(self):
        nb = portal_bin(False)
        if not os.path.exists(nb):
            self.skipTest('explorerqt-portal-nohooks not built')
        out = subprocess.run(['strings', '-a', nb], capture_output=True, text=True).stdout
        for word in ('EXPLORERQT_PORTAL_DIALOG', 'EXPLORERQT_PORTAL_MUTATE', 'EXPLORERQT_PORTAL_MAX_DIALOG_MS', 'EXPLORERQT_PORTAL_SYSROOT',
                     'EXPLORERQT_PORTAL_SYSTEMCTL', 'EXPLORERQT_PORTAL_IDLE_MS'):
            self.assertNotIn(word, out, word + ' is compiled into the release binary')
        # behaviourally: the fake dialog and a 0 ms reply delay are ignored, the delegation to the reference backend still happens
        sb = self.new(backend=None, portal=False)
        env = dict(sb.env, DISPLAY=':99', EXPLORERQT_PORTAL_DIALOG=FAKE_DIALOG, EXPLORERQT_PORTAL_MUTATE='nodelay,nodelegate')
        sb.backend = sb.procs.add(subprocess.Popen([nb, '--backend'], env=env, stderr=open(os.path.join(sb.root, 'logs', 'nb.err'), 'w')))
        sb.wait_name(BUS_NAME, 10)
        GLib, Gio = sb.GLib, sb.Gio
        t0 = time.monotonic()
        r = sb.conn.call_sync(BUS_NAME, '/org/freedesktop/portal/desktop', 'org.freedesktop.impl.portal.FileChooser', 'OpenFile',
                              GLib.Variant('(osssa{sv})', ('/org/freedesktop/portal/desktop/request/x/nh', '', '', 't', {})), GLib.VariantType('(ua{sv})'),
                              Gio.DBusCallFlags.NONE, 8000, None)
        el = time.monotonic() - t0
        resp, results = r.unpack()
        self.assertEqual(sb.dialog_calls(), [], 'the fake dialog was used by a release binary')
        self.assertEqual(results.get('uris'), [GTK_URI], 'no ../bin/explorerqt next to it: delegated')
        self.assertGreaterEqual(el, MIN - 0.001)


class OptInEndToEndTests(Base):
    def cli(self, sb, *args, **env):
        e = dict(sb.env)
        e.update(env)
        return subprocess.run([portal_bin(), *args], env=e, capture_output=True, text=True, timeout=30)

    def prepare_service_exec(self, sb):
        """The .service of the sandbox runs the backend by absolute path: make the health check see an executable file."""
        return portal_bin()

    def test_enable_restart_route_disable_restart_route(self):
        # installed files, NO user conf: reference backend answers
        sb = self.new(conf=None, backend=None)
        self.assertEqual(self.ok_call().results['uris'], [GTK_URI])
        # opt in by the CLI of the product (the dirs come from the environment of the sandbox; /usr/share is the bind-mounted sandbox one)
        st = json.loads(self.cli(sb, '--status', '--json').stdout)
        self.assertEqual(st['mode'], 'disabled')
        self.assertEqual(st['effective'], '/usr/share/xdg-desktop-portal/x-cinnamon-portals.conf')
        self.assertTrue(st['health']['ok'], st)
        p = self.cli(sb, '--enable', '--json')
        self.assertEqual(json.loads(p.stdout)['code'], 'enabled', p.stdout + p.stderr)
        conf = os.path.join(sb.env['XDG_CONFIG_HOME'], 'xdg-desktop-portal', 'portals.conf')
        self.assertIn('FileChooser=explorerqt;xapp;gtk;', open(conf).read())
        # the portal reads its configuration ONLY at start (measured): the running one still uses the old choice
        self.assertEqual(self.ok_call().results['uris'], [GTK_URI])
        sb.restart_portal()
        c = self.ok_call()
        self.assertEqual(c.results['uris'], ['file:///tmp/fake-dialog/chosen.txt'], 'after the restart the call reaches OUR dialog (backend activated by the bus)')
        self.assertTrue(sb.name_owner(BUS_NAME))
        self.assertEqual(len(sb.dialog_calls()), 1)
        # and the user's other portal settings survived the copy
        self.assertIn('Using', open(os.path.join(sb.root, 'logs', 'xdp.log')).read())
        # turn it off again
        p = self.cli(sb, '--disable', '--json')
        self.assertEqual(json.loads(p.stdout)['code'], 'disabled')
        self.assertFalse(os.path.exists(conf))
        sb.restart_portal()
        before = len(sb.dialog_calls())
        self.assertEqual(self.ok_call().results['uris'], [GTK_URI])
        self.assertEqual(len(sb.dialog_calls()), before, 'back to the reference backend')

    def test_user_conf_of_the_real_shape_is_kept_working_after_enable(self):
        # the same route when the user ALREADY had a portals.conf (with a line of their own): their other lines still apply after the restart
        sb = self.new(conf='[preferred]\ndefault=gtk;\norg.freedesktop.impl.portal.Secret=gnome-keyring;\n', backend=None)
        self.assertEqual(json.loads(self.cli(sb, '--enable', '--json').stdout)['code'], 'enabled')
        sb.restart_portal()
        self.assertEqual(self.ok_call().results['uris'], ['file:///tmp/fake-dialog/chosen.txt'])
        self.assertEqual(json.loads(self.cli(sb, '--disable', '--json').stdout)['code'], 'disabled')
        conf = os.path.join(sb.env['XDG_CONFIG_HOME'], 'xdg-desktop-portal', 'portals.conf')
        self.assertEqual(open(conf).read(), '[preferred]\ndefault=gtk;\norg.freedesktop.impl.portal.Secret=gnome-keyring;\n')

    def test_without_the_package_files_the_portal_falls_back_to_the_next_name(self):
        # opt-in left on, package removed (.portal gone): measured, the portal uses the next name of our list: gtk
        sb = self.new(backend=None, installed=False)
        self.assertEqual(self.ok_call().results['uris'], [GTK_URI])
        self.assertIsNone(sb.name_owner(BUS_NAME))


class IdleTests(Base):
    def test_backend_leaves_when_idle_and_the_bus_brings_it_back(self):
        sb = self.new(backend=None, service_env={'EXPLORERQT_PORTAL_IDLE_MS': '900'})
        self.assertEqual(self.ok_call().response, 0)
        pid1 = sb.name_pid(BUS_NAME)
        self.assertTrue(pid1)
        deadline = time.time() + 6
        while sb.name_owner(BUS_NAME) and time.time() < deadline:
            time.sleep(0.1)
        self.assertIsNone(sb.name_owner(BUS_NAME), 'the backend did not exit when idle')
        self.assertTrue(wait_dead(pid1, 3))
        self.assertEqual(self.ok_call().response, 0)          # activated again
        self.assertNotEqual(sb.name_pid(BUS_NAME), pid1)

    def test_backend_leaves_when_the_session_bus_goes_away(self):
        sb = self.new(backend=None)
        self.assertEqual(self.ok_call().response, 0)       # activated by the bus
        pid = sb.name_pid(BUS_NAME)
        self.assertTrue(pid)
        sb.bus.terminate()
        sb.bus.wait(5)
        self.assertTrue(wait_dead(pid, 4), 'an orphaned backend would stay forever after the session ends')

    def test_a_pending_dialog_keeps_the_backend_alive(self):
        sb = self.new(backend=None, dialog='slow:2.5', service_env={'EXPLORERQT_PORTAL_IDLE_MS': '700'})
        c = self.ok_call()
        self.assertEqual(c.response, 0)
        self.assertGreaterEqual(c.t_response, 2.4)


QT_SDK = os.path.join(REPO, '.deps', 'Qt', '6.8.3', 'gcc_64')


@unittest.skipUnless(ROOT and os.path.isdir(QT_SDK) and os.path.exists('/usr/bin/g++'), 'Qt 6.8 SDK or g++ missing')
class QtClientTests(Base):
    """Qt 6.8 with the xdgdesktopportal theme (the client of the 150 ms rule: it subscribes to Response only after it got the handle)."""
    N = 8
    client = None

    @classmethod
    def setUpClass(cls):
        out = os.path.join(ROOT, 'qt_open_test')
        r = subprocess.run(['g++', '-std=c++17', '-fPIC', os.path.join(REPO, 'tools/portal-spike/qt_open_test.cpp'), '-o', out,
                            '-I' + QT_SDK + '/include', '-I' + QT_SDK + '/include/QtCore', '-I' + QT_SDK + '/include/QtGui',
                            '-I' + QT_SDK + '/include/QtWidgets', '-L' + QT_SDK + '/lib', '-lQt6Widgets', '-lQt6Gui', '-lQt6Core',
                            '-Wl,-rpath,' + QT_SDK + '/lib'], capture_output=True, text=True)
        if r.returncode:
            raise unittest.SkipTest('cannot build the Qt client: ' + r.stderr[-300:])
        cls.client = out

    def run_qt(self, sb, mode='open', timeout=6):
        env = dict(sb.env, QT_QPA_PLATFORM='offscreen', QT_QPA_PLATFORMTHEME='xdgdesktopportal', QT_PLUGIN_PATH=QT_SDK + '/plugins',
                   LD_LIBRARY_PATH=QT_SDK + '/lib', NO_AT_BRIDGE='1')
        env.pop('DISPLAY', None)
        try:
            p = subprocess.run([self.client, mode], env=env, capture_output=True, text=True, timeout=timeout)
        except subprocess.TimeoutExpired:
            return None
        return [l[len('RESULT '):] for l in p.stdout.splitlines() if l.startswith('RESULT')]

    def rounds(self, sb, mode='open'):
        res = [self.run_qt(sb, mode) for _ in range(self.N)]
        return res, sum(1 for r in res if r is None)

    def test_qt_client_gets_the_dialog_and_the_cancel(self):
        sb = self.new(files=['/tmp/qt/chosen.txt'])
        res, hung = self.rounds(sb)
        self.assertEqual(hung, 0, 'Qt 6.8 hung %d/%d times waiting for Response' % (hung, self.N))
        self.assertTrue(all(r == ['/tmp/qt/chosen.txt'] for r in res), res)
        a = self.argv()
        self.assertEqual(self.opt(a, '--title'), 'Abrir (Qt spike)')
        self.assertEqual(self.opt(a, '--filter').split(';;')[0], 'Texto (*.txt *.md)')
        sb.set_dialog('cancel')
        res, hung = self.rounds(sb)
        self.assertEqual((hung, [r for r in res if r != ['']]), (0, []))      # cancelled: an empty string, never a hang
        sb.set_dialog('ok', ['/tmp/qt/a.txt', '/tmp/qt/b.txt'])
        self.assertEqual(self.run_qt(sb, 'openmulti'), ['/tmp/qt/a.txt', '/tmp/qt/b.txt', ''])

    def test_qt_client_fast_failure_path_does_not_hang(self):
        # the dangerous case of the spike: an answer that is ready in ~1 ms (here: no display -> instant answer of the reference backend)
        sb = self.new(display=None)
        sb.stop_proc(sb.backend)
        sb.start_backend({'EXPLORERQT_PORTAL_SYSTEMCTL': '/bin/false'}, display=None)
        res, hung = self.rounds(sb)
        self.assertEqual(hung, 0, 'Qt 6.8 hung %d/%d times: the answer came before it subscribed to Response' % (hung, self.N))
        self.assertTrue(all(r == ['/tmp/gtk-fake/from-gtk.txt'] for r in res), res)
        self.assertEqual(sb.dialog_calls(), [])


@unittest.skipUnless(ROOT and os.path.exists('/usr/bin/zenity') and os.path.exists('/usr/bin/Xephyr'), 'zenity/Xephyr missing')
class ZenityTests(Base):
    def run_zenity(self, sb, *args, timeout=25):
        disp = sb.xephyr()
        if not disp:
            self.skipTest('no private Xephyr here (needs the host DISPLAY for the nested server)')
        env = dict(sb.env, DISPLAY=disp, GTK_USE_PORTAL='1', NO_AT_BRIDGE='1', GDK_BACKEND='x11')
        env.pop('XAUTHORITY', None)
        t0 = time.monotonic()
        p = subprocess.run(['/usr/bin/zenity', *args], env=env, capture_output=True, text=True, timeout=timeout)
        return p, time.monotonic() - t0

    def test_gtk_client_with_gtk_use_portal_reaches_our_dialog(self):
        sb = self.new(files=['/tmp/zen/ä b.txt'])
        p, el = self.run_zenity(sb, '--file-selection', '--title=Zenity via portal', '--file-filter=Texto | *.txt *.md', '--file-filter=Todos | *')
        self.assertEqual((p.returncode, p.stdout.strip()), (0, '/tmp/zen/ä b.txt'), p.stderr[-800:] + sb.backend_stderr())
        a = self.argv()
        self.assertEqual((a[:2], self.opt(a, '--title')), (['--file-dialog', 'open'], 'Zenity via portal'))
        self.assertTrue(self.opt(a, '--filter').startswith('Texto (*.txt *.md)'), a)

    def test_gtk_client_save_and_cancel(self):
        sb = self.new(files=['/tmp/zen/novo.txt'])
        p, el = self.run_zenity(sb, '--file-selection', '--save', '--filename=/tmp/zen/novo.txt')
        self.assertEqual((p.returncode, p.stdout.strip()), (0, '/tmp/zen/novo.txt'), p.stderr[-800:])
        self.assertEqual(self.argv()[:2], ['--file-dialog', 'save'])
        sb.set_dialog('cancel')
        p, el = self.run_zenity(sb, '--file-selection')
        self.assertEqual(p.returncode, 1)

    def test_gtk_client_falls_through_to_the_reference_backend_when_ours_cannot_show(self):
        sb = self.new(env_extra={'EXPLORERQT_PORTAL_DIALOG': '/nonexistent'})
        p, el = self.run_zenity(sb, '--file-selection')
        self.assertEqual((p.returncode, p.stdout.strip()), (0, '/tmp/gtk-fake/from-gtk.txt'), p.stderr[-800:])


if __name__ == '__main__':
    unittest.main(verbosity=2)
