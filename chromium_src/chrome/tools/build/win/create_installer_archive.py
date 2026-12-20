# Copyright (c) 2023 The Brave Authors. All rights reserved.
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this file,
# You can obtain one at https://mozilla.org/MPL/2.0/.


import os
import re
import shutil
import subprocess

from os.path import join

import override_utils

from sign_binaries import sign_binaries


@override_utils.override_function(globals())
def GetPrevVersion(_, build_dir, _temp_dir, last_chrome_installer, output_name):
    # We override GetPrevVersion because it has an unwanted side effect. The
    # `temp_dir` it gets passed is actually the staging directory. The original
    # GetPrevVersion places the previous version's chrome.dll inside this
    # directory. But because it is the staging directory, the DLL then ends up
    # in (chrome.7z in) Brave's installation directory when the delta gets
    # applied. The next delta then sees an unexpected file hash and aborts.
    # The new implementation here returns the previous version without side
    # effects.

    if not last_chrome_installer:
        return ''
    lzma_exec = GetLZMAExec(build_dir)
    prev_archive_file = os.path.join(
        last_chrome_installer, output_name + ARCHIVE_SUFFIX
    )
    chrome_dll_glob = os.path.join(CHROME_DIR, '*', 'chrome.dll')
    cmd = [lzma_exec, 'l', '-slt', prev_archive_file, chrome_dll_glob]
    try:
        output = subprocess.check_output(
            cmd, stderr=subprocess.STDOUT, text=True
        )
    except subprocess.CalledProcessError as e:
        # pylint: disable=raise-missing-from
        raise Exception(
            "Error while running cmd: %s\n"
            "Exit code: %s\n"
            "Command output:\n%s" % (e.cmd, e.returncode, e.output)
        )
    prefix, suffix = chrome_dll_glob.split('*')
    pattern = re.escape(prefix) + r'(\d+\.\d+\.\d+\.\d+)' + re.escape(suffix)
    match = re.search(pattern, output)
    assert match, "Could not find " + pattern + " in output:\n" + output
    return match.group(1)


@override_utils.override_function(globals())
def CreateArchiveFiles(
    original_function, options, staging_dir, current_version, prev_version
):
    # At least as of this writing, `current_version` and `prev_version` are
    # actually two-tuple build numbers y.z, not four-tuple version numbers
    # w.x.y.z.
    current_version_full = BuildVersion()
    SignAndCopyPreSignedBinaries(
        options.skip_signing,
        options.output_dir,
        staging_dir,
        current_version_full,
    )
    return original_function(
        options, staging_dir, current_version, prev_version
    )


@override_utils.override_function(globals())
def PrepareSetupExec(original_function, options, current_version, prev_version):
    if options.skip_signing:
        return original_function(options, current_version, prev_version)
    build_dir_before = options.build_dir
    options.build_dir = join(options.build_dir, 'presigned_binaries')
    try:
        return original_function(options, current_version, prev_version)
    finally:
        options.build_dir = build_dir_before


def SignAndCopyPreSignedBinaries(
    skip_signing, output_dir, staging_dir, current_version
):
    if not skip_signing:
        sign_binaries(staging_dir)
        # Copy pre-signed files into the staging directory. This is important
        # when Widevine host verification is enabled, because it ensures that
        # the associated .sig files remain valid.
        src_dir = os.path.join(output_dir, 'presigned_binaries')
        chrome_dir = os.path.join(staging_dir, CHROME_DIR)
        version_dir = os.path.join(chrome_dir, current_version)
        shutil.copy(os.path.join(src_dir, 'brave.exe'), chrome_dir)
        shutil.copy(os.path.join(src_dir, 'chrome.dll'), version_dir)
