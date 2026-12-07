#!/usr/bin/env python3

# Copyright (c) 2026 The Brave Authors. All rights reserved.
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this file,
# You can obtain one at https://mozilla.org/MPL/2.0/.
"""Claude Code PreToolUse hook for Bash: enforces the "Destructive Operations"
rule of .claude/CLAUDE.md at the tool call instead of in prose.

A command that deletes build output (src/out), caches or anything else outside
this working tree and the temp dirs is not run silently: the hook answers
"ask", so a person approves it with the target in front of them. Deletions
inside the working tree and under temp dirs pass.

Input: the hook JSON on stdin. Output: nothing (no opinion) or a PreToolUse
"ask" decision on stdout. Any internal error falls back to "ask" for commands
that mention a delete, and to no opinion otherwise.
"""

import json
import os
import re
import shlex
import sys
from pathlib import Path

_RULE = ('.claude/CLAUDE.md, "Destructive Operations": never delete caches, '
         'build output directories or machine state outside the repo '
         'working tree without approval.')
_OPERATORS = {';', '&&', '||', '|', '&', '(', ')', '|&', ';;'}
_WRAPPERS = {'sudo', 'env', 'time', 'nice', 'nohup', 'command', 'exec',
             'builtin'}
_DELETERS = {'rm', 'rmdir', 'unlink', 'shred', 'trash', 'trash-put'}
_SHELLS = {'sh', 'bash', 'zsh', 'dash'}
_DELETE_HINT = re.compile(
    r'\b(rm|rmdir|unlink|shred|trash|clean)\b|-delete\b')


class Guard:
    """Decides whether a shell command needs a person's approval."""

    def __init__(self, brave_root, temp_roots, home):
        self.brave_root = Path(os.path.realpath(brave_root))
        self.temp_roots = [Path(os.path.realpath(root)) for root in temp_roots]
        self.home = home

    def reasons(self, command, cwd):
        """Returns a list of reasons to ask; empty when the command may run."""
        found = []
        for words in self._segments(command):
            cwd = self._check_segment(words, cwd, found)
        return found

    def _segments(self, command):
        # A newline separates commands like ';' does.
        lexer = shlex.shlex(command.replace('\n', ' ; '), posix=True,
                            punctuation_chars=True)
        lexer.whitespace_split = True
        segment = []
        for token in lexer:
            if token in _OPERATORS:
                if segment:
                    yield segment
                segment = []
            else:
                segment.append(token)
        if segment:
            yield segment

    def _check_segment(self, words, cwd, found):
        """Adds reasons for one simple command; returns the cwd after it."""
        words = self._strip_prefix(words)
        if not words:
            return cwd
        name = os.path.basename(words[0])
        args = words[1:]
        if name == 'cd':
            return self._cd(args, cwd)
        if name in _SHELLS and '-c' in args[:-1]:
            script = args[args.index('-c') + 1]
            found.extend(self.reasons(script, cwd))
        elif name == 'xargs':
            inner = [arg for arg in args if not arg.startswith('-')]
            if inner and os.path.basename(inner[0]) in _DELETERS:
                found.append('xargs feeds an unknown list of paths to '
                             f'{inner[0]}; list the targets explicitly')
        elif name in _DELETERS:
            self._check_paths(name, self._operands(args), cwd, found)
        elif name == 'find':
            self._check_find(args, cwd, found)
        elif name == 'gn' and args[:1] == ['clean']:
            found.append('gn clean wipes a build output directory')
        elif name in ('ninja', 'autoninja') and self._is_ninja_clean(args):
            found.append(f'{name} -t clean wipes build output')
        return cwd

    def _strip_prefix(self, words):
        """Drops env assignments and wrappers such as sudo or timeout 60."""
        index = 0
        while index < len(words):
            word = words[index]
            if re.match(r'^[A-Za-z_][A-Za-z0-9_]*=', word):
                index += 1
            elif word in _WRAPPERS:
                index += 1
                while index < len(words) and words[index].startswith('-'):
                    index += 1
            elif word == 'timeout':
                index += 1
                while index < len(words) and words[index].startswith('-'):
                    index += 1
                index += 1  # the duration
            else:
                break
        return words[index:]

    def _cd(self, args, cwd):
        targets = [arg for arg in args if not arg.startswith('-')]
        if not targets:
            return self.home
        target = self._expand(targets[0])
        if target is None:
            return cwd
        return os.path.normpath(os.path.join(cwd, target))

    @staticmethod
    def _operands(args):
        operands = []
        options_done = False
        for arg in args:
            if not options_done and arg == '--':
                options_done = True
            elif options_done or not arg.startswith('-'):
                operands.append(arg)
        return operands

    @staticmethod
    def _is_ninja_clean(args):
        return any(arg == '-t' and following == 'clean'
                   for arg, following in zip(args, args[1:])) or (
                       '-tclean' in args)

    def _check_find(self, args, cwd, found):
        deletes = '-delete' in args or any(
            arg in ('-exec', '-execdir', '-ok', '-okdir') and
            os.path.basename(following) in _DELETERS
            for arg, following in zip(args, args[1:]))
        if not deletes:
            return
        starts = []
        for arg in args:
            if arg.startswith('-') or arg in ('(', '!'):
                break
            starts.append(arg)
        self._check_paths('find -delete', starts or ['.'], cwd, found)

    def _check_paths(self, tool, paths, cwd, found):
        for raw in paths:
            expanded = self._expand(raw)
            if expanded is None:
                found.append(f'{tool} {raw}: the target is not known before '
                             'the command runs; expand it and name the path')
                continue
            target = Path(os.path.realpath(os.path.join(cwd, expanded)))
            if target == self.brave_root and tool != 'find -delete':
                found.append(f'{tool} {raw}: deletes the whole working tree')
            elif not self._is_disposable(target):
                found.append(f'{tool} {raw}: {target} is outside the working '
                             'tree and the temp dirs')

    def _is_disposable(self, target):
        return any(target.is_relative_to(root)
                   for root in [self.brave_root, *self.temp_roots])

    def _expand(self, word):
        """Expands ~ and $HOME; None when other substitutions remain."""
        if word == '~' or word.startswith('~/'):
            word = self.home + word[1:]
        word = re.sub(r'\$\{HOME\}|\$HOME\b', lambda _: self.home, word)
        if '$' in word or '`' in word:
            return None
        return word


def _temp_roots():
    roots = {'/tmp', '/var/tmp', '/dev/shm'}
    if os.environ.get('TMPDIR'):
        roots.add(os.environ['TMPDIR'])
    return sorted(roots)


def _ask(reasons):
    reason = 'Approval needed. ' + '; '.join(reasons) + '. Rule: ' + _RULE
    print(json.dumps({'hookSpecificOutput': {
        'hookEventName': 'PreToolUse',
        'permissionDecision': 'ask',
        'permissionDecisionReason': reason,
    }}))


def main():
    command = ''
    try:
        payload = json.load(sys.stdin)
        if payload.get('tool_name') != 'Bash':
            return 0
        command = payload.get('tool_input', {}).get('command', '')
        cwd = payload.get('cwd') or os.getcwd()
        guard = Guard(brave_root=Path(__file__).resolve().parents[2],
                      temp_roots=_temp_roots(),
                      home=os.path.expanduser('~'))
        reasons = guard.reasons(command, cwd)
    except Exception as error:  # pylint: disable=broad-except
        if not _DELETE_HINT.search(command):
            return 0
        reasons = [f'the guard could not read the command ({error})']
    if reasons:
        _ask(reasons)
    return 0


if __name__ == '__main__':
    sys.exit(main())
