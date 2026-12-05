<!--
Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
This Source Code Form is subject to the terms of the Mozilla Public
License, v. 2.0. If a copy of the MPL was not distributed with this file,
You can obtain one at https://mozilla.org/MPL/2.0/.
-->

# Contributing to Growser

Growser is a browser built on Brave's open-source code. This repository is
our fork of [brave-core](https://github.com/brave/brave-core): upstream Brave
with our changes on top. The root `CONTRIBUTING.md` is Brave's and describes
Brave's process; this file describes ours.

## Reporting a bug

Open an issue in this repository. Please include:

- the Growser version (shown at `growser://settings/help`) and the operating
  system;
- the steps that reproduce the problem, what you expected and what happened;
- a screenshot if it helps.

If the same problem happens in Brave too, it is most likely Brave's: please
also report it to [brave/brave-browser](https://github.com/brave/brave-browser/issues).

Security problems: write to support@growser.org instead of opening a public
issue.

## Sending a change

1. Fork this repository and branch off `build-line`, our trunk. Pull requests
   go to `build-line`; `master` is a stale copy of Brave's and is never built.
2. Build as [brave-core's README](../README.md) describes, with this
   repository checked out as `src/brave`.
3. Keep one subject per pull request and per commit, and add tests for the
   behaviour you change.
4. Changes to Chromium code go in as patches (`patches/`, `chromium_src/`),
   the way brave-core does it; never as edits in the Chromium tree itself.
5. Mark every line you change in Chromium or upstream Brave code with a
   `// Growser` comment, so the change is easy to find on the next upstream
   merge. The maintainer adds the tracker number when merging.

A pull request is merged after the maintainer has built it and run the
release checks locally. Changes that are useful to every Brave user belong
in [brave/brave-core](https://github.com/brave/brave-core) instead.

## License

Growser is licensed under the [Mozilla Public License 2.0](../LICENSE). By
sending a pull request you agree that your contribution is licensed under
the same terms.
