#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
"""Mutation check: run the session tests with ONE protection of the backend switched off (EXPLORERQT_PORTAL_MUTATE=<name>, a switch that
exists only in the test-hooks build) and require that the tests that guard it FAIL.
  check_mutation.py <mutation> <test name substring> [...]      exit 0 = every named test failed, 77 = session tests not runnable here"""
import os, re, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))


def main():
    mutation, expected = sys.argv[1], sys.argv[2:]
    env = dict(os.environ, EXPLORERQT_PORTAL_MUTATE=mutation)
    module = os.environ.get('PORTAL_MUTATION_MODULE', 'test_session')
    p = subprocess.run([sys.executable, os.path.join(HERE, 'run_portal_tests.py'), module], env=env, capture_output=True, text=True, timeout=900)
    if p.returncode == 77:
        print(p.stdout)
        return 77
    failed = re.findall(r'^(?:FAIL|ERROR): (\w+)', p.stderr + p.stdout, re.M)
    print('mutation %s: %d test(s) failed: %s' % (mutation, len(failed), ', '.join(sorted(failed))))
    missing = [e for e in expected if not any(e in f for f in failed)]
    if p.returncode == 0 or missing:
        print('NOT CAUGHT: ' + ', '.join(missing or ['(the whole suite passed)']))
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
