---
name: correct
description: "Find the mistakes agents keep repeating in this repo and make each one impossible. Try architecture first, then types and lints, then Claude Code hooks, then tests, and write prose last. Prove each check fails on a real past mistake. Use for /correct."
disable-model-invocation: true
---

# Correct

The owner keeps correcting agents in this repo for the same mistakes. Change the repo so the next agent can't make them.

Assume every contributor is an agent that sees only the files it opened, copies the nearest example, and takes the shortest path that compiles. Design the repo so a change that looks right from one file is right for the whole repo.

## Find the mistake classes

Read the project `CLAUDE.md`/`AGENTS.md` (especially any "lessons" section), recent commits, `git log --grep=revert -i`, review comments, and comments that explain workarounds. Group the mistakes into classes. A class counts once it has happened twice.

Write the inventory as a table before changing anything: lesson or class, evidence (commit, file:line, lesson number), and one of `obsolete`, `restates code`, `enforceable`, `judgment`.

## Fix each class at the highest level that works

1. **Eliminate it with architecture.** Give each piece of state one owner and each task one supported way. Hide internals so the wrong import fails. Replace hand-synced lists with one source of truth. Delete old ways and dead code an agent would copy.
2. **Enforce it in the code.** Types so the bad state can't be written. If bad code still compiles, a lint or CI check whose error names the file, type, or function to use instead. If the pattern is already common, fail only when a change adds more. A script that refuses a wrong environment (wrong shell, wrong tool version) belongs here too.
3. **Enforce it at the tool call.** When the mistake is an agent command, not code (killing processes by name, running a build in the wrong shell, staging everything, wrong commit author), add a Claude Code `PreToolUse` hook in the project's `.claude/settings.json`. The hook script reads the tool-call JSON from stdin, exits 2 to block, and its stderr names the correct command. Keep all guards in one small script with one class per rule and logging, so a rule is one entry, not one more hook.
4. **Test the behavior.** Fix or delete any test that still passes when the behavior it checks breaks, or that fails when only the internals change.
5. **Write prose last, only for judgment calls.** Nothing fails when an agent skips it.

## Fix and prove

Fix the most frequent classes now, one commit per class, on the current branch. Prove each new check fails on a real past mistake: replay the recorded bad command or code through it, and show it passes the correct alternative. Run the same check locally and in CI where CI exists. Exceptions go on the offending line with a reason, an expiry date, and the owner's approval.

## Keep the rule table

Keep a "Rule → enforcer" table in the project `CLAUDE.md` that pairs each rule with what enforces it (`hook: <rule id>`, `lint: <name>`, `test: <path>`, `prose`). When a lesson gets an enforcer, replace its prose with the table row. Delete lessons classified `obsolete` or `restates code`. When the owner corrects you, fix the mistake and add the rule. If the rule was already there and nothing enforces it, that's a repeat, so fix it at the highest level in the same change. Drop a rule once its mistake can't happen.

**Reply:** each class with its evidence, the level you picked, why a higher level didn't work, and the proof output.

Adapted from pstack (cursor/plugins), MIT, see `../LICENSE-pstack`.
