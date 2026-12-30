#!/usr/bin/env python3
# Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this file,
# You can obtain one at https://mozilla.org/MPL/2.0/.
"""growser#503: the Web Store button labels, for every language, as a script.

The labels are Brave's translations in brave_extension's _locales. That
extension is compiled out, and ours has no _locales on disk, so the four
labels are read here at build time and written as labels.js, which the
manifest loads before webstore.js:

    make_labels.py --locales <_locales dir> --output <labels.js>
                   --depfile <file>
"""

import argparse
import json
import os
import sys

KEYS = ('addToChrome', 'addToBrave', 'removeFromChrome', 'removeFromBrave')

# Transifex calls Norwegian Bokmal "no"; Chromium calls it "nb" (the same
# bridge as brave_extension's BUILD.gn).
RENAMES = {'no': 'nb'}


def read_labels(locales_dir):
    """locale -> {key: label}, every locale that has the English row's keys."""
    table = {}
    read = []
    for locale in sorted(os.listdir(locales_dir)):
        path = os.path.join(locales_dir, locale, 'messages.json')
        if not os.path.isfile(path):
            continue
        read.append(path)
        with open(path, encoding='utf-8') as f:
            messages = json.load(f)
        table[RENAMES.get(locale, locale)] = {
            key: messages[key]['message']
            for key in KEYS if key in messages
        }
    english = table.get('en_US', {})
    if set(english) != set(KEYS):
        raise SystemExit(f'en_US lacks {sorted(set(KEYS) - set(english))} '
                         f'in {locales_dir}')
    return table, read


def main(argv):
    parser = argparse.ArgumentParser()
    parser.add_argument('--locales', required=True)
    parser.add_argument('--output', required=True)
    parser.add_argument('--depfile')
    args = parser.parse_args(argv)

    table, read = read_labels(args.locales)
    with open(args.output, 'w', encoding='utf-8', newline='\n') as f:
        f.write('globalThis.GROWSER_WEBSTORE_LABELS = ')
        json.dump(table, f, ensure_ascii=False, sort_keys=True, indent=1)
        f.write(';\n')
    if args.depfile:
        with open(args.depfile, 'w', encoding='utf-8', newline='\n') as f:
            f.write(args.output + ': ' +
                    ' '.join(p.replace(os.sep, '/') for p in read) + '\n')


if __name__ == '__main__':
    main(sys.argv[1:])
