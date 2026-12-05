#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
"""Opt-in (explorerqt-portal --status/--enable/--disable/--forget) in file sandboxes: no session, no portal, no D-Bus.
Every run has its own HOME/XDG_* and its own fake /etc and /usr/share (EXPLORERQT_PORTAL_SYSROOT, a switch that exists only in test builds)."""
import hashlib, json, os, shutil, stat, subprocess, sys, tempfile, unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from portal_harness import portal_bin, REPO

SYSTEM_CONF = ('[preferred]\ndefault=xapp;gtk;\norg.freedesktop.impl.portal.Secret=gnome-keyring;\n')
BASE = None


def rd(path, mode='r'):
    with open(path, mode) as f:
        return f.read()


def wr(path, data, mode='w'):
    with open(path, mode) as f:
        f.write(data)


def sha(path):
    return hashlib.sha256(rd(path, 'rb')).hexdigest()


def tree(root):
    out = {}
    for dp, dn, fn in os.walk(root, followlinks=False):
        for n in dn + fn:
            p = os.path.join(dp, n)
            out[os.path.relpath(p, root)] = ('d' if os.path.isdir(p) and not os.path.islink(p) else ('l:' + os.readlink(p) if os.path.islink(p) else sha(p)))
    return out


class Box:
    def __init__(self, desktop='X-Cinnamon', installed=True, system_conf=SYSTEM_CONF, system_conf_name='x-cinnamon-portals.conf', binary=portal_bin()):
        self.root = tempfile.mkdtemp(prefix='w31opt-', dir=os.environ.get('TMPDIR') or None)
        r = self.root
        self.home, self.cfg, self.state, self.data = [os.path.join(r, d) for d in ('home', 'cfg', 'state', 'data')]
        self.sysroot = os.path.join(r, 'sys')
        for d in (self.home, self.cfg, self.state, self.data, self.sysroot):
            os.makedirs(d)
        self.xdp_sys = os.path.join(self.sysroot, 'usr/share/xdg-desktop-portal')
        os.makedirs(os.path.join(self.xdp_sys, 'portals'))
        if system_conf is not None:
            wr(os.path.join(self.xdp_sys, system_conf_name), system_conf)
        self.exe = os.path.join(r, 'backend')
        wr(self.exe, '#!/bin/sh\n')
        os.chmod(self.exe, 0o755)
        if installed:
            shutil.copy(os.path.join(REPO, 'packaging/portal/explorerqt.portal'), os.path.join(self.xdp_sys, 'portals/explorerqt.portal'))
            sd = os.path.join(self.sysroot, 'usr/share/dbus-1/services')
            os.makedirs(sd)
            wr(os.path.join(sd, 'org.freedesktop.impl.portal.desktop.explorerqt.service'), 
                '[D-BUS Service]\nName=org.freedesktop.impl.portal.desktop.explorerqt\nExec=%s --backend\n' % self.exe)
        self.env = {'PATH': '/usr/bin:/bin', 'HOME': self.home, 'XDG_CONFIG_HOME': self.cfg, 'XDG_DATA_HOME': self.data, 'XDG_STATE_HOME': self.state,
                    'XDG_CONFIG_DIRS': os.path.join(r, 'noconf'), 'XDG_DATA_DIRS': os.path.join(r, 'nodata'), 'XDG_CURRENT_DESKTOP': desktop,
                    'EXPLORERQT_PORTAL_SYSROOT': self.sysroot, 'LANG': 'C.UTF-8', 'XDG_RUNTIME_DIR': os.path.join(r, 'rt')}
        self.binary = binary
        self.conf_dir = os.path.join(self.cfg, 'xdg-desktop-portal')
        self.conf = os.path.join(self.conf_dir, 'portals.conf')

    def run(self, *args, env=None):
        e = dict(self.env)
        e.update(env or {})
        p = subprocess.run([self.binary, *args], env=e, capture_output=True, text=True, timeout=30)
        return p

    def lines(self, path):
        return rd(path).splitlines()

    def js(self, action):
        p = self.run(action, '--json')
        return p.returncode, json.loads(p.stdout)

    def status(self):
        return self.js('--status')[1]

    def sandbox_tree(self):
        return tree(self.root)

    def cleanup(self):
        subprocess.run(['chmod', '-R', 'u+rwX', self.root])
        shutil.rmtree(self.root, ignore_errors=True)


class OptInTests(unittest.TestCase):
    def box(self, **kw):
        b = Box(**kw)
        self.addCleanup(b.cleanup)
        return b

    def lines(self, path):
        return rd(path).splitlines()

    # --- the basic cycle ------------------------------------------------------------------------------------------------------------
    def test_status_on_a_clean_system_is_disabled_and_changes_nothing(self):
        b = self.box()
        before = b.sandbox_tree()
        st = b.status()
        self.assertEqual(st['mode'], 'disabled')
        self.assertTrue(st['health']['ok'])
        self.assertEqual(st['effective'], os.path.join(b.xdp_sys, 'x-cinnamon-portals.conf'))
        self.assertEqual(st['target'], b.conf)
        self.assertEqual(b.sandbox_tree(), before, '--status wrote something')

    def test_status_shows_the_recorded_profile_and_the_command_line_records_none(self):
        # the command line has no profile of its own (it is not the explorer): a record it makes names no profile, which is the default one
        b = self.box()
        rc, r = b.js('--enable')
        self.assertEqual(r['code'], 'enabled')
        self.assertEqual(b.status()['profile'], '')
        state = os.path.join(b.state, 'explorerqt', 'portal-optin', 'state.json')
        rec = json.loads(rd(state))
        self.assertNotIn('profile', rec)
        for value, shown in (('visual-preview', 'visual-preview'), ('../x', ''), ('a b', ''), ('x\n', ''), ('', ''), (7, '')):
            rec['profile'] = value
            with open(state, 'w') as f:
                json.dump(rec, f)
            st = b.status()
            self.assertEqual((st['mode'], st['profile']), ('enabled', shown), repr(value))   # a bad name never makes the record unusable
        # and --disable still undoes the original change whatever the profile says
        rc, r = b.js('--disable')
        self.assertEqual(r['code'], 'disabled')
        self.assertFalse(os.path.exists(b.conf))

    def test_enable_copies_the_system_conf_and_changes_only_the_file_chooser_line(self):
        b = self.box()
        before = b.sandbox_tree()
        rc, r = b.js('--enable')
        self.assertEqual((rc, r['outcome'], r['code'], r['restartNeeded']), (0, 'done', 'enabled', True), r)
        text = rd(b.conf)
        # default= and Secret= survive (the user file REPLACES the system one: measured in the spike)
        self.assertIn('default=xapp;gtk;', text)
        self.assertIn('org.freedesktop.impl.portal.Secret=gnome-keyring;', text)
        self.assertIn('org.freedesktop.impl.portal.FileChooser=explorerqt;xapp;gtk;', text)
        self.assertEqual(stat.S_IMODE(os.stat(b.conf).st_mode), 0o644)
        # exactly the files we claim: the conf, its directory, our state; nothing else anywhere in the sandbox
        added = set(b.sandbox_tree()) - set(before)
        self.assertEqual(added, {'cfg/xdg-desktop-portal', 'cfg/xdg-desktop-portal/portals.conf', 'state/explorerqt', 'state/explorerqt/portal-optin',
                                 'state/explorerqt/portal-optin/state.json'}, added)
        self.assertEqual(b.status()['mode'], 'enabled')
        # system file untouched
        self.assertEqual(rd(os.path.join(b.xdp_sys, 'x-cinnamon-portals.conf')), SYSTEM_CONF)

    def test_disable_removes_the_file_we_created_and_the_directories(self):
        b = self.box()
        before = b.sandbox_tree()
        b.js('--enable')
        rc, r = b.js('--disable')
        self.assertEqual((rc, r['code'], r['restartNeeded']), (0, 'disabled', True), r)
        self.assertFalse(os.path.exists(b.conf))
        self.assertEqual(b.sandbox_tree(), before, 'enable + disable leaves the sandbox exactly as it was')
        self.assertFalse(os.path.exists(b.conf_dir), 'the directory we created is gone')
        self.assertEqual(b.status()['mode'], 'disabled')
        self.assertEqual({k for k in b.sandbox_tree() if k.startswith('cfg/')}, set())

    def test_enable_twice_and_disable_twice_are_idempotent(self):
        b = self.box()
        self.assertEqual(b.js('--enable')[1]['code'], 'enabled')
        h = sha(b.conf)
        self.assertEqual(b.js('--enable')[1]['code'], 'already-enabled')
        self.assertEqual(sha(b.conf), h)
        self.assertEqual(b.js('--disable')[1]['code'], 'disabled')
        r = b.js('--disable')
        self.assertEqual((r[0], r[1]['code'], r[1]['outcome']), (0, 'not-enabled', 'no-change'))

    def test_nothing_is_restarted_and_the_text_says_how(self):
        b = self.box()
        p = b.run('--enable')
        self.assertEqual(p.returncode, 0)
        self.assertIn('systemctl --user restart xdg-desktop-portal', p.stdout)
        self.assertIn('Nothing was restarted', p.stdout)

    # --- a conf the user already had ---------------------------------------------------------------------------------------------------
    def test_preexisting_user_conf_is_backed_up_edited_in_place_and_restored_byte_for_byte(self):
        b = self.box()
        os.makedirs(b.conf_dir)
        original = ('# my own\n[preferred]\n# keep me\ndefault=gtk;\norg.freedesktop.impl.portal.FileChooser=kde;gtk;\n'
                    'org.freedesktop.impl.portal.Secret=gnome-keyring;\n\n[other]\nx=1\n')
        wr(b.conf, original)
        os.chmod(b.conf, 0o600)
        rc, r = b.js('--enable')
        self.assertEqual(r['code'], 'enabled', r)
        new = rd(b.conf)
        self.assertEqual(new, original.replace('FileChooser=kde;gtk;', 'FileChooser=explorerqt;kde;gtk;'))   # ONLY that line changed
        backup = os.path.join(b.state, 'explorerqt/portal-optin/original-portals.conf')
        self.assertEqual(rd(backup), original, 'a verified backup exists')
        self.assertEqual(stat.S_IMODE(os.stat(backup).st_mode), 0o600)
        self.assertEqual(stat.S_IMODE(os.stat(b.conf).st_mode), 0o644)
        rc, r = b.js('--disable')
        self.assertEqual(r['code'], 'disabled')
        self.assertEqual(rd(b.conf), original)
        self.assertEqual(stat.S_IMODE(os.stat(b.conf).st_mode), 0o600, 'mode restored')
        self.assertFalse(os.path.exists(backup))

    def test_user_conf_without_the_line_gets_it_after_the_last_key_of_preferred(self):
        b = self.box()
        os.makedirs(b.conf_dir)
        wr(b.conf, '[preferred]\ndefault=xapp;gtk;\n\n[x]\na=b\n')
        b.js('--enable')
        self.assertEqual(rd(b.conf), '[preferred]\ndefault=xapp;gtk;\norg.freedesktop.impl.portal.FileChooser=explorerqt;xapp;gtk;\n\n[x]\na=b\n')
        b.js('--disable')
        self.assertEqual(rd(b.conf), '[preferred]\ndefault=xapp;gtk;\n\n[x]\na=b\n')

    def test_user_conf_without_a_preferred_section_gets_one(self):
        b = self.box()
        os.makedirs(b.conf_dir)
        wr(b.conf, '# only a comment\n')
        b.js('--enable')
        self.assertEqual(rd(b.conf), '# only a comment\n[preferred]\norg.freedesktop.impl.portal.FileChooser=explorerqt;gtk;\n')

    def test_a_conf_that_already_starts_with_our_name_is_left_alone(self):
        b = self.box()
        os.makedirs(b.conf_dir)
        txt = '[preferred]\norg.freedesktop.impl.portal.FileChooser=explorerqt;gtk;\n'
        wr(b.conf, txt)
        rc, r = b.js('--enable')
        self.assertEqual((r['outcome'], r['code']), ('no-change', 'already-configured'), r)
        self.assertEqual(rd(b.conf), txt)
        self.assertEqual(b.status()['mode'], 'disabled', 'no record: we never claim what we did not write')

    def test_file_chooser_none_is_not_overridden(self):
        b = self.box()
        os.makedirs(b.conf_dir)
        wr(b.conf, '[preferred]\norg.freedesktop.impl.portal.FileChooser=none\n')
        rc, r = b.js('--enable')
        self.assertEqual((rc, r['outcome'], r['code']), (1, 'refused', 'file-chooser-none'), r)
        self.assertEqual(rd(b.conf), '[preferred]\norg.freedesktop.impl.portal.FileChooser=none\n')

    def test_symlinked_conf_is_refused_not_replaced(self):
        b = self.box()
        os.makedirs(b.conf_dir)
        real = os.path.join(b.root, 'dotfiles-portals.conf')
        wr(real, '[preferred]\ndefault=gtk;\n')
        os.symlink(real, b.conf)
        rc, r = b.js('--enable')
        self.assertEqual((rc, r['code']), (1, 'target-is-symlink'), r)
        self.assertTrue(os.path.islink(b.conf))
        self.assertEqual(rd(real), '[preferred]\ndefault=gtk;\n')

    def test_huge_conf_is_refused(self):
        b = self.box()
        os.makedirs(b.conf_dir)
        wr(b.conf, '# x\n' * 40000)
        self.assertEqual(b.js('--enable')[1]['code'], 'target-too-large')

    # --- somebody else changed the file after us -----------------------------------------------------------------------------------------
    def test_modified_by_others_is_never_edited_by_disable_or_enable(self):
        b = self.box()
        b.js('--enable')
        with open(b.conf, 'a') as f:
            f.write('org.freedesktop.impl.portal.Settings=gtk;\n')
        mine = rd(b.conf)
        self.assertEqual(b.status()['mode'], 'modified-by-others')
        for action in ('--disable', '--enable'):
            rc, r = b.js(action)
            self.assertEqual((rc, r['outcome'], r['code']), (1, 'refused', 'modified-by-others'), (action, r))
            self.assertEqual(rd(b.conf), mine, action + ' touched a file changed by somebody else')
        # --forget drops OUR record only; then the user's file is theirs
        self.assertEqual(b.js('--forget')[1]['code'], 'forgotten')
        self.assertEqual(rd(b.conf), mine)
        self.assertEqual(b.status()['mode'], 'disabled')

    def test_modified_even_by_one_byte_is_detected_by_hash(self):
        b = self.box()
        b.js('--enable')
        data = bytearray(rd(b.conf, 'rb'))
        data[-2] ^= 0x01
        wr(b.conf, bytes(data), 'wb')
        self.assertEqual(b.js('--disable')[1]['code'], 'modified-by-others')

    def test_stale_record_after_the_file_went_back_is_cleaned_without_touching_it(self):
        b = self.box()
        b.js('--enable')
        os.remove(b.conf)    # the user deleted it: nothing of ours is active any more
        self.assertEqual(b.status()['mode'], 'stale')
        rc, r = b.js('--disable')
        self.assertEqual(r['code'], 'stale-record')
        self.assertFalse(os.path.exists(os.path.join(b.state, 'explorerqt/portal-optin/state.json')))
        self.assertEqual(b.js('--enable')[1]['code'], 'enabled')

    def test_corrupt_record_is_reported_and_not_acted_on(self):
        b = self.box()
        b.js('--enable')
        wr(os.path.join(b.state, 'explorerqt/portal-optin/state.json'), '{not json')
        mine = rd(b.conf)
        self.assertEqual(b.js('--disable')[1]['code'], 'state-corrupt')
        self.assertEqual(b.js('--enable')[1]['code'], 'state-corrupt')
        self.assertEqual(rd(b.conf), mine)
        self.assertEqual(b.status()['problem'], 'state-corrupt')

    def test_backup_that_no_longer_matches_blocks_the_restore(self):
        b = self.box()
        os.makedirs(b.conf_dir)
        wr(b.conf, '[preferred]\ndefault=gtk;\n')
        b.js('--enable')
        wr(os.path.join(b.state, 'explorerqt/portal-optin/original-portals.conf'), 'tampered')
        mine = rd(b.conf)
        self.assertEqual(b.js('--disable')[1]['code'], 'restore-failed')
        self.assertEqual(rd(b.conf), mine)

    # --- desktops ---------------------------------------------------------------------------------------------------------------------
    def test_two_desktops_in_xdg_current_desktop_use_the_one_that_has_a_system_conf(self):
        b = self.box(desktop='Foo:X-Cinnamon:Bar')
        st = b.status()
        self.assertEqual(st['effective'], os.path.join(b.xdp_sys, 'x-cinnamon-portals.conf'))
        # the documented order, desktops in the given order (lower case), then portals.conf, for each location
        first = [os.path.basename(p) for p in st['searchOrder'][:4]]
        self.assertEqual(first, ['foo-portals.conf', 'x-cinnamon-portals.conf', 'bar-portals.conf', 'portals.conf'])
        b.js('--enable')
        self.assertIn('default=xapp;gtk;', rd(b.conf))

    def test_user_desktop_specific_conf_is_the_target_because_the_portal_reads_it_first(self):
        b = self.box(desktop='Foo:X-Cinnamon')
        os.makedirs(b.conf_dir)
        spec = os.path.join(b.conf_dir, 'foo-portals.conf')
        wr(spec, '[preferred]\ndefault=gtk;\n')
        generic = os.path.join(b.conf_dir, 'portals.conf')
        wr(generic, '[preferred]\ndefault=kde;\n')
        st = b.status()
        self.assertEqual((st['effective'], st['target']), (spec, spec))
        b.js('--enable')
        self.assertIn('FileChooser=explorerqt;gtk;', rd(spec))
        self.assertEqual(rd(generic), '[preferred]\ndefault=kde;\n', 'the shadowed file is not touched')
        b.js('--disable')
        self.assertEqual(rd(spec), '[preferred]\ndefault=gtk;\n')

    def test_user_conf_of_a_desktop_that_is_not_ours_does_not_shadow_the_target(self):
        b = self.box(desktop='X-Cinnamon')
        os.makedirs(b.conf_dir)
        wr(os.path.join(b.conf_dir, 'gnome-portals.conf'), '[preferred]\ndefault=gtk;\n')
        self.assertEqual(b.status()['target'], b.conf)

    def test_without_any_system_conf_a_minimal_file_is_written(self):
        b = self.box(system_conf=None)
        self.assertEqual(b.status()['effective'], '')
        b.js('--enable')
        self.assertEqual(b.lines(b.conf)[1:], ['[preferred]', 'org.freedesktop.impl.portal.FileChooser=explorerqt;gtk;'])

    def test_user_conf_in_another_config_dir_level_is_not_the_target(self):
        # a portals.conf under XDG_CONFIG_DIRS is lower than the user's: the user file is created and the other one is only the base
        b = self.box()
        d = os.path.join(b.root, 'noconf', 'xdg-desktop-portal')
        os.makedirs(d)
        wr(os.path.join(d, 'portals.conf'), '[preferred]\ndefault=zzz;\n')
        b.env['XDG_CONFIG_DIRS'] = os.path.join(b.root, 'noconf')
        self.assertEqual(b.status()['effective'], os.path.join(d, 'portals.conf'))
        b.js('--enable')
        self.assertIn('default=zzz;', rd(b.conf))
        self.assertEqual(rd(os.path.join(d, 'portals.conf')), '[preferred]\ndefault=zzz;\n')

    # --- the files of the system -------------------------------------------------------------------------------------------------------
    def test_enable_is_refused_while_the_system_files_are_missing(self):
        b = self.box(installed=False)
        before = b.sandbox_tree()
        rc, r = b.js('--enable')
        self.assertEqual((rc, r['code']), (1, 'files-not-installed'), r)
        self.assertEqual(b.sandbox_tree(), before)
        self.assertFalse(b.status()['health']['ok'])

    def test_enable_is_refused_when_the_service_points_at_a_missing_binary(self):
        b = self.box()
        os.remove(b.exe)
        rc, r = b.js('--enable')
        self.assertEqual((rc, r['code']), (1, 'files-not-installed'), r)
        self.assertIn(b.exe, r['detail'])

    def test_status_warns_when_enabled_but_the_binary_vanished(self):
        b = self.box()
        b.js('--enable')
        os.remove(b.exe)
        p = b.run('--status')
        self.assertIn('INCOMPLETE', p.stdout)
        self.assertIn('--disable', p.stdout)
        # and the user can still turn it off
        self.assertEqual(b.js('--disable')[1]['code'], 'disabled')

    def test_base_source_change_is_reported(self):
        b = self.box()
        b.js('--enable')
        wr(os.path.join(b.xdp_sys, 'x-cinnamon-portals.conf'), 'org.freedesktop.impl.portal.Wallpaper=xapp;gtk;\n', 'a')
        self.assertTrue(b.status()['baseSourceChanged'])

    # --- hygiene -----------------------------------------------------------------------------------------------------------------------
    def test_no_leftover_temporary_files_and_state_dir_is_private(self):
        b = self.box()
        b.js('--enable')
        names = []
        for dp, dn, fn in os.walk(b.root):
            names += fn
        self.assertFalse([n for n in names if n.endswith('.tmp') or '.XXXXXX' in n or n.startswith('.')], names)
        sd = os.path.join(b.state, 'explorerqt/portal-optin')
        self.assertEqual(stat.S_IMODE(os.stat(os.path.join(sd, 'state.json')).st_mode), 0o600)
        self.assertEqual(stat.S_IMODE(os.stat(sd).st_mode) & 0o077, 0)

    def test_the_real_home_is_not_involved(self):
        # the sandbox env is complete: the module must not fall back to the real ~ (HOME unset would use it)
        b = self.box()
        real_conf = os.path.expanduser('~/.config/xdg-desktop-portal')
        existed = os.path.exists(real_conf)
        b.js('--enable'); b.js('--disable')
        self.assertEqual(os.path.exists(real_conf), existed)

    def test_the_release_binary_ignores_the_sysroot_switch(self):
        nb = portal_bin(False)
        if not os.path.exists(nb):
            self.skipTest('explorerqt-portal-nohooks not built')
        b = self.box(binary=nb)
        st = b.status()
        # without the hook the fixed /usr/share and /etc are used: the sandbox's system conf is NOT seen
        self.assertNotEqual(st['effective'], os.path.join(b.xdp_sys, 'x-cinnamon-portals.conf'))
        self.assertNotIn(b.sysroot, json.dumps(st))

    def test_unknown_arguments_and_json_for_the_backend_are_usage_errors(self):
        b = self.box()
        self.assertEqual(b.run('--bogus').returncode, 2)
        self.assertEqual(b.run('--backend', '--json').returncode, 2)


if __name__ == '__main__':
    unittest.main(verbosity=2)
