#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
"""A FAKE `explorerqt` that imitates the contract of `--file-dialog` (docs/fidelity/file-dialog-design.md 4.1), for the portal tests only.

Strict like the real parser must be: `--file-dialog <mode>` first, every option takes the next token as its value, an unknown option is a
usage error (exit 2). What it does is chosen by <FAKE_DIALOG_DIR>/mode, read on every run:
  ok            print {"accepted":true,"files":<files file>,"filter":<selected filter or ''>} and exit 0
  pick2         like ok, but answers the SECOND filter of --filter (to see current_filter mapped back)
  cancel        exit 1
  exit2         exit 2        crash  SIGABRT         garbage  print junk, exit 0        empty  exit 0 with accepted:true and no files
  hang          sleep         hang-noterm  sleep, ignoring SIGTERM        slow:N  wait N seconds then ok
  raw           write <dir>/raw verbatim to stdout (hostile bytes), exit 0        big  write 5 MiB
`--remember-key K` is checked like the real parser does (letters, digits and -_.{}:, 1..80, not starting with '-' or '.').
The REAL backend puts `--profile NAME` (a valid profile name, nothing else) in front of `--file-dialog` when the opt-in record has one; the fake
accepts exactly that shape and logs the name.
Every run appends {argv, env subset, pid, cwd} to <dir>/calls.jsonl (no paths of the user's files: they are the test's own).
"""
import json, os, signal, sys, time

d = os.environ.get('FAKE_DIALOG_DIR', '')
args = sys.argv[1:]
MODES = {'open', 'open-multiple', 'save', 'folder'}
VALUE_OPTS = {'--title', '--dir', '--name', '--filter', '--selected-filter', '--default-suffix', '--accept-label', '--remember-key'}
if os.environ.get('FAKE_ACCEPT_PARENT') == '1':
    VALUE_OPTS.add('--parent-xid')
FLAGS = {'--json', '--print0', '--no-confirm-overwrite', '--hide-filter-details'}


def usage(msg):
    sys.stderr.write('fake_dialog: ' + msg + '\n')
    sys.exit(2)


import re
profile = None
full = list(args)   # what the backend really passed (logged as is)
if len(args) >= 2 and args[0] == '--profile':
    if not re.fullmatch(r'[A-Za-z0-9_-]{1,64}', args[1]):
        usage('invalid profile name')
    profile, args = args[1], args[2:]
# QApplication would eat `-style Fusion` of the launcher; the fake has no launcher
if not args or args[0] != '--file-dialog' or len(args) < 2 or args[1] not in MODES:
    usage('first arguments must be --file-dialog <mode>')
opts = {}
i = 2
while i < len(args):
    a = args[i]
    if a in FLAGS:
        opts[a] = True
        i += 1
    elif a in VALUE_OPTS:
        if i + 1 >= len(args):
            usage('missing value for ' + a)
        opts[a] = args[i + 1]
        if a == '--remember-key' and not re.fullmatch(r'[A-Za-z0-9_{}:][A-Za-z0-9_.{}:-]{0,79}', args[i + 1]):   # the real parser's rule
            usage('invalid --remember-key')
        i += 2
    else:
        usage('unknown option ' + a)

mode = 'ok'
try:
    mode = open(os.path.join(d, 'mode')).read().strip() or 'ok'
except OSError:
    pass
try:
    with open(os.path.join(d, 'calls.jsonl'), 'a') as f:
        f.write(json.dumps({'argv': full, 'profile': profile, 'mode': args[1], 'opts': opts, 'pid': os.getpid(), 'cwd': os.getcwd(), 'behaviour': mode,
                            'env': {k: os.environ.get(k) for k in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'QT_QPA_PLATFORMTHEME',
                                                                      'GTK_USE_PORTAL', 'QT_PLUGIN_PATH', 'HOME', 'XDG_CONFIG_HOME', 'XDG_DATA_HOME',
                                                                      'XDG_CACHE_HOME', 'XDG_STATE_HOME', 'XDG_RUNTIME_DIR', 'XDG_DATA_DIRS')}}) + '\n')
    with open(os.path.join(d, 'pids'), 'a') as f:
        f.write('%d\n' % os.getpid())
except OSError:
    pass

files = ['/tmp/fake-dialog/chosen.txt']
try:
    files = json.load(open(os.path.join(d, 'files')))
except (OSError, ValueError):
    pass
filters = [x for x in opts.get('--filter', '').split(';;') if x]
chosen = opts.get('--selected-filter', filters[0] if filters else '')


def out(obj):
    sys.stdout.write(json.dumps(obj, ensure_ascii=False) + '\n')
    sys.stdout.flush()


if mode == 'ok':
    out({'accepted': True, 'files': files, 'filter': chosen})
elif mode == 'pick2':
    out({'accepted': True, 'files': files, 'filter': filters[1] if len(filters) > 1 else chosen})
elif mode == 'cancel':
    sys.exit(1)
elif mode == 'exit2':
    sys.exit(2)
elif mode == 'crash':
    os.kill(os.getpid(), signal.SIGABRT)
    time.sleep(5)
elif mode == 'garbage':
    sys.stdout.write('this is not json\n')
elif mode == 'empty':
    out({'accepted': True, 'files': [], 'filter': ''})
elif mode in ('hang', 'hang-noterm'):
    if mode == 'hang-noterm':
        signal.signal(signal.SIGTERM, signal.SIG_IGN)
    time.sleep(3600)
elif mode.startswith('slow:'):
    time.sleep(float(mode[5:]))
    out({'accepted': True, 'files': files, 'filter': chosen})
elif mode == 'raw':
    sys.stdout.buffer.write(open(os.path.join(d, 'raw'), 'rb').read())
    sys.stdout.buffer.flush()
elif mode == 'big':
    sys.stdout.buffer.write(b'x' * (5 << 20))
    sys.stdout.buffer.flush()
else:
    usage('unknown behaviour ' + mode)
