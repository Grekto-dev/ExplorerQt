#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
"""scripts/portal-system-files.sh and the data files of packaging/portal: only with --destdir sandboxes or a recording stub instead of sudo.
Nothing here ever runs sudo or writes under the real /usr."""
import os, shutil, stat, subprocess, sys, tempfile, unittest

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, '..', '..'))
SCRIPT = os.path.join(REPO, 'scripts', 'portal-system-files.sh')
PORTAL = 'usr/share/xdg-desktop-portal/portals/explorerqt.portal'
SERVICE = 'usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service'
REAL = ['/' + PORTAL, '/' + SERVICE]


def rd(p, m='r'):
    with open(p, m) as f:
        return f.read()


class SystemFiles(unittest.TestCase):
    def setUp(self):
        self.root = tempfile.mkdtemp(prefix='w31sf-', dir=os.environ.get('TMPDIR') or None)
        self.addCleanup(shutil.rmtree, self.root, True)
        self.dest = os.path.join(self.root, 'dest')
        self.prefix = os.path.join(self.root, 'opt', 'explorerqt')
        os.makedirs(os.path.join(self.prefix, 'libexec'))
        exe = os.path.join(self.prefix, 'libexec', 'explorerqt-portal')
        with open(exe, 'w') as f:
            f.write('#!/bin/sh\n')
        os.chmod(exe, 0o755)

    def run_script(self, *args, inp='', env=None):
        e = {'PATH': '/usr/bin:/bin', 'HOME': self.root, 'TMPDIR': self.root, 'LANG': 'C.UTF-8'}
        e.update(env or {})
        return subprocess.run(['bash', SCRIPT, *args], env=e, input=inp, capture_output=True, text=True, timeout=30)

    def files(self):
        out = []
        for dp, dn, fn in os.walk(self.dest):
            out += [os.path.relpath(os.path.join(dp, f), self.dest) for f in fn]
        return sorted(out)

    def test_install_into_a_destdir_writes_exactly_the_two_files_with_the_prefix_in_exec(self):
        p = self.run_script('install', '--destdir', self.dest, '--prefix', self.prefix, '--yes', env={'PORTAL_SYSTEM_FILES_SUDO': '/bin/false'})
        self.assertEqual(p.returncode, 0, p.stderr)      # /bin/false as the "sudo" program: it was never called
        self.assertEqual(self.files(), sorted([PORTAL, SERVICE]))
        self.assertEqual(stat.S_IMODE(os.stat(os.path.join(self.dest, PORTAL)).st_mode), 0o644)
        svc = rd(os.path.join(self.dest, SERVICE))
        self.assertIn('Exec=%s/libexec/explorerqt-portal --backend\n' % self.prefix, svc)
        self.assertIn('Name=org.freedesktop.impl.portal.desktop.explorerqt\n', svc)
        self.assertNotIn('@', svc)
        self.assertEqual(rd(os.path.join(self.dest, PORTAL)), rd(os.path.join(REPO, 'packaging/portal/explorerqt.portal')))
        self.assertIn('install -D -m 0644', p.stdout)      # the plan is printed
        self.assertNotIn('/bin/false', p.stdout)

    def test_the_plan_is_printed_and_a_no_changes_nothing(self):
        p = self.run_script('install', '--destdir', self.dest, '--prefix', self.prefix, inp='n\n')
        self.assertEqual(p.returncode, 1)
        self.assertIn('What will be done', p.stdout)
        self.assertIn(os.path.join(self.dest, PORTAL), p.stdout)
        self.assertIn('do NOT turn anything on', p.stdout)
        self.assertEqual(self.files(), [])

    def test_the_question_is_in_english_and_only_y_proceeds(self):
        self.assertIn("read -r -p 'Continue? [y/N] '", rd(SCRIPT))   # read -p only shows the prompt on a terminal: check the source
        for answer, writes in (('y\n', True), ('Y\n', True), ('yes\n', True), ('n\n', False), ('\n', False), ('s\n', False), ('', False)):
            p = self.run_script('install', '--destdir', self.dest, '--prefix', self.prefix, inp=answer)
            self.assertEqual(p.returncode, 0 if writes else 1, (answer, p.stdout, p.stderr))
            self.assertEqual(len(self.files()), 2 if writes else 0, answer)
            if writes:
                self.assertIn('Done.', p.stdout)
                self.run_script('remove', '--destdir', self.dest, '--yes')
            else:
                self.assertIn('Cancelled; nothing was changed.', p.stdout)
        self.assertNotRegex(p.stdout + p.stderr, '[^\\x00-\\x7f]')   # no Portuguese (or any non-ASCII) left in the user messages

    def test_status_says_missing_and_not_ours_in_english(self):
        st = self.run_script('status', '--destdir', self.dest, '--prefix', self.prefix)
        self.assertIn('missing', st.stdout)
        os.makedirs(os.path.dirname(os.path.join(self.dest, PORTAL)))
        with open(os.path.join(self.dest, PORTAL), 'w') as f:
            f.write('[portal]\nDBusName=somebody.else\n')
        st = self.run_script('status', '--destdir', self.dest, '--prefix', self.prefix)
        self.assertIn('present, NOT ours', st.stdout)
        self.assertNotRegex(st.stdout + st.stderr, '[^\\x00-\\x7f]')

    def test_second_install_is_a_no_op_and_remove_deletes_only_ours(self):
        self.run_script('install', '--destdir', self.dest, '--prefix', self.prefix, '--yes')
        p = self.run_script('install', '--destdir', self.dest, '--prefix', self.prefix, '--yes')
        self.assertIn('nothing to do', p.stdout.lower())
        st = self.run_script('status', '--destdir', self.dest, '--prefix', self.prefix)
        self.assertIn('present (ours)', st.stdout)
        self.assertIn('identical to what', st.stdout)
        p = self.run_script('remove', '--destdir', self.dest, '--yes')
        self.assertEqual(p.returncode, 0, p.stderr)
        self.assertEqual(self.files(), [])
        self.assertIn('Nothing to do.', self.run_script('remove', '--destdir', self.dest, '--yes').stdout)

    def test_a_file_that_is_not_ours_is_never_overwritten_or_removed(self):
        os.makedirs(os.path.dirname(os.path.join(self.dest, PORTAL)))
        with open(os.path.join(self.dest, PORTAL), 'w') as f:
            f.write('[portal]\nDBusName=somebody.else\n')
        for args in (('install', '--prefix', self.prefix), ('remove',)):
            p = self.run_script(*args, '--destdir', self.dest, '--yes')
            self.assertEqual(p.returncode, 2, args)
            self.assertIn('not an ExplorerQt file', p.stderr)
        self.assertEqual(rd(os.path.join(self.dest, PORTAL)), '[portal]\nDBusName=somebody.else\n')

    def test_a_symlink_at_the_target_is_refused(self):
        self.run_script('install', '--destdir', self.dest, '--prefix', self.prefix, '--yes')
        target = os.path.join(self.dest, SERVICE)
        os.remove(target)
        os.symlink(os.path.join(self.dest, PORTAL), target)     # points at one of our own files: still a link
        p = self.run_script('install', '--destdir', self.dest, '--prefix', self.prefix, '--yes')
        self.assertEqual(p.returncode, 2)
        self.assertIn('symbolic link', p.stderr)

    def test_hostile_prefixes_are_rejected_before_anything_happens(self):
        for bad in ('relative/dir', '/opt/with space', '/opt/../etc', '/opt/a;rm -rf x', '/opt/$(touch x)', '/opt/`x`', "/opt/q'uote", '/opt/%h', '/opt/é', ''):
            p = self.run_script('install', '--destdir', self.dest, '--prefix', bad, '--yes')
            self.assertEqual(p.returncode, 2, repr(bad))
            self.assertEqual(self.files(), [], repr(bad))

    def test_without_destdir_it_asks_sudo_for_exactly_two_installs_and_only_after_the_plan(self):
        if any(os.path.exists(p) for p in REAL):
            self.skipTest('ExplorerQt portal files are really installed on this machine: the real-path plan would differ')
        log = os.path.join(self.root, 'sudo.log')
        stub = os.path.join(self.root, 'sudo-stub')
        with open(stub, 'w') as f:
            f.write('#!/bin/sh\nprintf "%%s\\n" "$*" >> %s\n' % log)
        os.chmod(stub, 0o755)
        p = self.run_script('install', '--prefix', self.prefix, inp='n\n', env={'PORTAL_SYSTEM_FILES_SUDO': stub})
        self.assertEqual(p.returncode, 1)
        self.assertFalse(os.path.exists(log), 'declining the question must not run sudo')
        self.assertIn(stub + ' install -D -m 0644 -o root -g root', p.stdout.replace('\\', ''))   # the plan names the privileged commands first
        p = self.run_script('install', '--prefix', self.prefix, '--yes', env={'PORTAL_SYSTEM_FILES_SUDO': stub})
        self.assertEqual(p.returncode, 0, p.stderr)
        lines = rd(log).splitlines()
        self.assertEqual(len(lines), 2, lines)
        for line, dst in zip(lines, ('/' + PORTAL, '/' + SERVICE)):
            self.assertTrue(line.startswith('install -D -m 0644 -o root -g root -- '), line)
            self.assertTrue(line.endswith(' ' + dst), line)

    def test_without_destdir_a_prefix_without_the_executable_is_refused(self):
        if any(os.path.exists(p) for p in REAL):
            self.skipTest('really installed here')
        log = os.path.join(self.root, 'sudo.log')
        stub = os.path.join(self.root, 'sudo-stub')
        with open(stub, 'w') as f:
            f.write('#!/bin/sh\necho called >> %s\n' % log)
        os.chmod(stub, 0o755)
        p = self.run_script('install', '--prefix', os.path.join(self.root, 'nowhere'), '--yes', env={'PORTAL_SYSTEM_FILES_SUDO': stub})
        self.assertEqual(p.returncode, 2)
        self.assertIn('does not exist or is not executable', p.stderr)
        self.assertFalse(os.path.exists(log))

    def test_status_of_the_real_system_only_reads(self):
        p = self.run_script('status')
        self.assertEqual(p.returncode, 0, p.stderr)
        self.assertIn('.portal', p.stdout)

    def test_data_files_follow_the_contract(self):
        portal = rd(os.path.join(REPO, 'packaging/portal/explorerqt.portal'))
        self.assertIn('DBusName=org.freedesktop.impl.portal.desktop.explorerqt\n', portal)
        self.assertIn('Interfaces=org.freedesktop.impl.portal.FileChooser;\n', portal)
        # UseIn must not be a real desktop name: the old mechanism must never choose us on its own
        use_in = [l for l in portal.splitlines() if l.startswith('UseIn=')]
        self.assertEqual(use_in, ['UseIn=x-explorerqt-optin'])
        self.assertNotIn('org.freedesktop.impl.portal.AppChooser', portal)   # only the one interface we implement
        svc = rd(os.path.join(REPO, 'packaging/portal/org.freedesktop.impl.portal.desktop.explorerqt.service.in'))
        self.assertIn('Exec=@PREFIX@/libexec/explorerqt-portal --backend\n', svc)
        self.assertNotIn('SystemdService', svc)
        self.assertNotIn('User=', svc)


if __name__ == '__main__':
    unittest.main(verbosity=2)
