<!-- Growser-448: replaces Brave's guide, which GitHub would show here.
On an upstream merge keep this version. -->

# Contributing to Growser

Growser is a browser built on Brave's open-source code. This repository is
our fork of [brave-core](https://github.com/brave/brave-core): upstream Brave
with our changes on top. Brave's own guide is
[in brave-core](https://github.com/brave/brave-core/blob/master/CONTRIBUTING.md);
this one describes ours.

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

1. Fork this repository and branch off `main`, our trunk. Pull requests
   go to `main`.
2. Build as [brave-core's README](README.md) describes, with this
   repository checked out as `src/brave`.
3. Keep one subject per pull request and per commit, and add tests for the
   behaviour you change.
4. Changes to Chromium code go in as patches (`patches/`, `chromium_src/`),
   the way brave-core does it; never as edits in the Chromium tree itself.
5. Mark every line you change in Chromium or upstream Brave code with a
   `// Growser-gh<n>` comment, where `<n>` is the number of the issue in
   this repository that the change belongs to (for example
   `// Growser-gh22`), so the change is easy to find on the next upstream
   merge. Without an issue, write `// Growser` and the maintainer adds the
   number when merging. Markers of the form `Growser-<n>` refer to an older
   tracker; leave them as they are.
6. A new file starts with your own copyright line and the MPL-2.0 notice,
   in the comment style of the file type:

   ```
   Copyright (c) <year> <your name>. All rights reserved.
   This Source Code Form is subject to the terms of the Mozilla Public
   License, v. 2.0. If a copy of the MPL was not distributed with this file,
   You can obtain one at https://mozilla.org/MPL/2.0/.
   ```

   A file you only edit keeps its header.
7. If your change builds on another open pull request, branch from that
   pull request's branch and make it the base of yours; say so in the
   description. They are merged bottom up, and the base is switched to
   `main` once the lower one is in. Bring a branch up to date by merging,
   not by force-pushing over commits a reviewer has seen.

A pull request is merged after the maintainer has built it and run the
release checks locally. Changes that are useful to every Brave user belong
in [brave/brave-core](https://github.com/brave/brave-core) instead.

## License

Growser is licensed under the [Mozilla Public License 2.0](LICENSE). By
sending a pull request you agree that your contribution is licensed under
the same terms.
