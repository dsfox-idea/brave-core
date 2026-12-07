This is the Brave Core repository, which contains a set of complex changes and
scripts used for deeply modifying Chromium to make the Brave browser for
windows, mac, linux, android and ios.

All files in this src/brave directory are for Brave customizations. The chromium
repository is the parent directory at src/ and all other children of that
directory.

## Language

Everything that goes into this repository is English only: code, code
comments, commit messages, branch names, PR titles and descriptions,
docs. Russian (or any other language) may appear only as quoted data -
UI strings, test fixtures, or verification output being cited.

## Conventions

- Keep comments, commit messages, and PR descriptions succinct — essential "why"
  only.

## Development Tasks

When asked to explore a task, read only the docs that you need from docs/ using
the list at docs/README.md

When working directly on code, consult with only relevant best practices listed
at docs/best_practices.md

## Design System (Leo / Nala)

For any UI or visual work (WebUI, desktop views, Android, iOS), use Leo/Nala as
the design reference and quality bar:

- Read `node_modules/@brave/leo/AGENTS.md` (the pinned Leo version) for tokens,
  components, icons, and Storybook references.
- Check the result against docs/best-practices/nala.md before finishing or
  reviewing.

## Destructive Operations

- NEVER delete caches, build output directories, or any machine state outside
  the repo working tree (e.g. `~/.cache/*`, `out/` dirs). This is forbidden even
  when it looks like the only fix. Always ask first, explain what the deletion
  costs, and wait for approval.

## Rule → enforcer

A rule without a check is a wish. When agents repeat a mistake, add a check
(type, lint, test, or a `PreToolUse` guard in `.claude/hooks/guard_commands.py`
with a test) and a row here rather than stronger wording; `/correct` walks
through it.

| Rule | Enforced by |
|---|---|
| Destructive Operations | hook: `.claude/hooks/guard_commands.py` asks before `rm`/`find -delete` outside the working tree and temp dirs, `gn clean`, `ninja -t clean`; test: `.claude/hooks/test_guard_commands.py` |
| Language, Conventions, Design System | prose |

Hook tests: `python3 -m unittest discover -s .claude/hooks -p 'test_*.py'`.

## Engineering skills

Started by hand, from `agents/skills/` (MIT, `agents/skills/LICENSE-pstack`):

- `/blast-radius`: what a change breaks beyond its diff, and proof of the one
  fact it is safe because of.
- `/benchmark-checklist`: vet a measured number (memory, startup, speed)
  before reporting it.
- `/correct`: turn a repeated agent mistake into a check.
- `/create-verification-skill`: generate a `verify-<app>` skill that drives
  the built browser and keeps evidence.

<!--
  For any further personal preferences, create your own CLAUDE.md in a parent
  directory, e.g. ~/Development/Brave/CLAUDE.md, or ~/.claude/CLAUDE.md (for
  global instructions), or see more options at
  https://code.claude.com/docs/en/memory#claude-md-files
  -->
