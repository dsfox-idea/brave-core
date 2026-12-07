#!/usr/bin/env python3

# Copyright (c) 2026 The Brave Authors. All rights reserved.
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this file,
# You can obtain one at https://mozilla.org/MPL/2.0/.
"""Tests for guard_commands.py.

Run: python3 -m unittest discover -s .claude/hooks -p 'test_*.py'
"""

import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from guard_commands import Guard  # pylint: disable=wrong-import-position

HOOK = Path(__file__).with_name('guard_commands.py')
BRAVE_ROOT = Path(__file__).resolve().parents[2]
SRC = BRAVE_ROOT.parent


class GuardTest(unittest.TestCase):

    def setUp(self):
        self.guard = Guard(brave_root=BRAVE_ROOT,
                           temp_roots=['/tmp', '/var/tmp'],
                           home='/home/dev')

    def assertAsks(self, command, cwd=str(BRAVE_ROOT)):
        self.assertTrue(self.guard.reasons(command, cwd),
                        f'expected an ask for: {command}')

    def assertPasses(self, command, cwd=str(BRAVE_ROOT)):
        self.assertEqual([], self.guard.reasons(command, cwd))

    def test_build_output_asks(self):
        self.assertAsks('rm -rf ../out/Component')
        self.assertAsks(f'rm -rf {SRC}/out')
        self.assertAsks('cd .. && rm -rf out/Release')
        self.assertAsks('cd ..\nrm -rf out/*')
        self.assertAsks('gn clean ../out/Component')
        self.assertAsks('autoninja -C ../out/Component -t clean')
        self.assertAsks(f'find {SRC}/out -name "*.o" -delete')
        self.assertAsks('find ../out -name x -exec rm {} +')

    def test_caches_and_home_ask(self):
        self.assertAsks('rm -rf ~/.cache/ms-playwright')
        self.assertAsks('rm -rf "$HOME/.cache"')
        self.assertAsks('rm -rf ${HOME}/.pnpm-store')
        self.assertAsks('sudo rm -rf /var/cache/apt')

    def test_whole_working_tree_asks(self):
        self.assertAsks('rm -rf .')
        self.assertAsks(f'rm -rf {BRAVE_ROOT}')

    def test_unknown_targets_ask(self):
        self.assertAsks('rm -rf "$BUILD_DIR"')
        self.assertAsks('rm -rf $(cat list.txt)')
        self.assertAsks('find ../out -name x | xargs rm -f')

    def test_wrapped_commands_ask(self):
        self.assertAsks('bash -c "rm -rf ../out"')
        self.assertAsks('timeout 60 rm -rf ../out')
        self.assertAsks('FOO=1 env rm -rf ~/.cache')
        self.assertAsks('git status; rm -r -- ../out')

    def test_past_temp_cleanups_pass(self):
        # Recorded from earlier agent sessions in this workspace.
        self.assertPasses('rm -rf /tmp/prrev/repo && mkdir -p /tmp/prrev/repo '
                          '&& cd /tmp/prrev/repo && git init -q')
        self.assertPasses('cd /tmp && rm -rf /tmp/pr69clone && timeout 300 '
                          'git clone -q --depth 1 https://example.com/x.git')

    def test_working_tree_edits_pass(self):
        self.assertPasses('rm browser/foo.cc browser/foo.h')
        self.assertPasses('rm -rf components/foo/test/data/tmp')
        self.assertPasses('find . -name "*.orig" -delete')
        self.assertPasses('cd /tmp && rm -rf scratch')

    def test_non_deleting_commands_pass(self):
        self.assertPasses('autoninja -C ../out/Component brave')
        self.assertPasses('ls ../out; git diff --stat')
        self.assertPasses('find ../out -name args.gn')
        self.assertPasses('echo "rm -rf ../out"')
        self.assertPasses('git rm --cached foo.txt')


class HookProcessTest(unittest.TestCase):
    """Runs the hook as Claude Code does: JSON in on stdin, JSON out."""

    def run_hook(self, payload):
        result = subprocess.run([sys.executable, '-I', str(HOOK)],
                                input=json.dumps(payload),
                                capture_output=True, text=True, timeout=10,
                                check=True)
        return result.stdout

    def test_asks_with_reason(self):
        output = json.loads(self.run_hook({
            'tool_name': 'Bash', 'cwd': str(BRAVE_ROOT),
            'tool_input': {'command': 'rm -rf ../out/Component'}}))
        decision = output['hookSpecificOutput']
        self.assertEqual('ask', decision['permissionDecision'])
        self.assertIn('Destructive Operations',
                      decision['permissionDecisionReason'])

    def test_silent_on_safe_command(self):
        self.assertEqual('', self.run_hook({
            'tool_name': 'Bash', 'cwd': str(BRAVE_ROOT),
            'tool_input': {'command': 'git status'}}))

    def test_unparsable_delete_asks(self):
        output = self.run_hook({
            'tool_name': 'Bash', 'cwd': str(BRAVE_ROOT),
            'tool_input': {'command': 'rm -rf "../out'}})
        self.assertIn('"ask"', output)

    def test_temp_dir_from_environment_passes(self):
        with tempfile.TemporaryDirectory() as scratch:
            env = dict(os.environ, TMPDIR=scratch)
            result = subprocess.run(
                [sys.executable, '-I', str(HOOK)],
                input=json.dumps({
                    'tool_name': 'Bash', 'cwd': str(BRAVE_ROOT),
                    'tool_input': {'command': f'rm -rf {scratch}/x'}}),
                capture_output=True, text=True, timeout=10, check=True,
                env=env)
            self.assertEqual('', result.stdout)


if __name__ == '__main__':
    unittest.main()
