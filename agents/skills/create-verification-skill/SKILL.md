---
name: create-verification-skill
description: "Generate a project-local verify-<app> skill that drives the app the way a user does and captures evidence, with a feature map. Any language, framework, or platform. Use for /create-verification-skill or when a project has no scripted way to prove UI/CLI/service behavior."
disable-model-invocation: true
---

# Create a verification skill

Every serious project needs a scripted way to drive the real app and prove behavior: launch it, exercise a feature the way a user would, and capture evidence. This skill generates that as a project-local skill at `<repo>/.claude/skills/verify-<app>/`. You write it for the next agent, not for a human: it will be read cold, mid-task, by an agent that has never seen the app. The built-in `run` skill covers one-off launches; this skill makes the recipe durable and adds proof standards and a feature map.

## 1. Interview the repo, not the owner

Answer these from the codebase. Ask the owner only what you cannot observe.

- **Surface:** what does a user touch? Web UI, CLI/TUI, desktop app, API, browser extension, game, library? Pick the primary one and note the rest.
- **Run:** how does the app start locally? Prefer the repo's own documented command (package scripts, Makefile, README). Note ports, env vars (from `.env`), seed data, auth.
- **Drive:** how can an agent interact with it programmatically? Existing harnesses first: Playwright specs, test runners, curl-able endpoints, a debug port. Then a generic recipe: browser/CDP for web and Electron, a PTY harness for CLI/TUI, plain HTTP for services.
- **Observe:** what evidence can be captured? Screenshots, terminal transcripts, response bodies, logs, exit codes, DB state.
- **Isolate:** can two instances run side by side (ports, data dirs, profiles)? If not, say so in the generated skill. Refusing to drive a shared instance beats corrupting the owner's session. Launch prints a run id; every later command takes it, so parallel sessions never share a "current run" pointer.
- **Side effects:** journeys never create real accounts, send mail, or write to a shared or production backend. A step that would is marked unreachable.

If the checkout doesn't build or start as-is, fix only what blocks verification and report the rest. A skill written against a broken base teaches wrong steps.

## 2. Generate the skill

Write `.claude/skills/verify-<app>/SKILL.md` with YAML frontmatter (`name: verify-<app>` and a `description` naming the app, the surface, and when to use it) and these sections, each grounded in what the interview found, no placeholders:

- **Launch:** the exact command that starts the app for verification, and how to tell it's ready. Ready means usable, not just that a process answers. Launch must reach a usable state from an empty data dir. Include teardown. For a short-lived CLI: build once, then run each drive in its own process.
- **Doctor:** one read-only check that answers "is this instance worth driving?": process up, right build, port owned by us, auth valid. Separate hard failures from warnings: a dependency that is absent by design (no local backend) warns.
- **Drive:** the harness recipe with real selectors and commands from this repo. Prefer stable handles (ARIA labels, data attributes, prompt strings, routes) over coordinates. Pin locale, time zone and viewport in the harness, or labels change with the OS language. Three outcomes with distinct exit codes: pass, fail, and unreachable (a precondition is missing, with the reason). Unreachable is never reported as pass.
- **Evidence:** what to capture and where it goes. Proof standards: exercise the real user path, not internal setters or test-only endpoints; capture the action and the resulting state; verify side effects (files written, rows inserted, messages sent); mocks only where a production boundary already isolates the external system. Verify what a dry-run really skips by observing, not by its name.
- **Cleanup:** tear down what the run created. Never kill by process name; kill the process tree you started, after checking the recorded PID still owns the run's port (Windows reuses PIDs fast). Then confirm no child is left. Cleanup never removes the evidence; name where it survives, and keep that folder gitignored.
- **Helpers:** any script the skill ships is runnable and its invocation is shown in the skill body. Scripts resolve dependencies from the app's own folder (Node: `createRequire`), not from the skill folder.
- **Windows:** `npx`/`npm` are `.cmd` files, so spawn them through a shell; bind to `127.0.0.1`, not `localhost` (it may resolve to `::1`); find a port owner with `Get-NetTCPConnection`/`netstat -ano`; spawn servers `detached` and hidden; in Git Bash set `MSYS_NO_PATHCONV=1` for arguments starting with `/`. Write commands that run in PowerShell, not only POSIX shells.

## 3. Seed the feature map

Create `.claude/skills/verify-<app>/features/README.md` plus one file per user-facing feature (the top 3-5 to start, from routes, commands, menus, or docs). Follow the shape in `references/feature-map-example/`. Each feature file has four H2s: `Sub-features`, `How to get to it (user POV)`, `Driving it with <harness>`, `Gotchas`. If seed data lacks a precondition a journey needs, the journey reports a failure and the reason goes in `Gotchas`. Never weaken a journey to make it pass.

## 4. Prove the generated skill before handing it over

Run its own instructions end to end once: launch, doctor, drive ONE mapped feature, capture evidence, clean up. After cleanup, confirm the evidence still exists at the named location. Fix what fails, and run the generated cleanup after every failed iteration so broken attempts don't strand processes and ports. A generated skill that was never executed is a draft, not a deliverable. If you proved it in a stand-in for the real target, list every setup step the stand-in did that the target will not.

Commit the generated skill on the current branch. Check first that `.claude/` is not gitignored and the evidence folder is.

Adapted from pstack (cursor/plugins), MIT, see `../LICENSE-pstack`.
