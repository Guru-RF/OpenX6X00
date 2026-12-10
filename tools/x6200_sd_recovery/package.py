#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""The release asset of the X6200 SD recovery tool (issue #47): the script itself, byte for byte.

    python3 -I tools/x6200_sd_recovery/package.py --version v0.3.16 --out-dir DIR >> DIR/SHA256SUMS

Writes DIR/OpenX6X00-x6200-sd-recovery-v0.3.16.py, equal to x6200_sd_recovery.py beside this file, never over a
file: it is named by a hard link only, so DIR must be on a file system with hard links (not FAT or exFAT). Prints
its SHA256SUMS line on stdout, and on stderr its size, SHA-256 and git blob id: made from the tag's
checkout, the blob id is what `git rev-parse v0.3.16:tools/x6200_sd_recovery/x6200_sd_recovery.py` gives, so anyone
can make the same asset again. Only text goes in (at most 256 KiB, UTF-8 without NUL or CR, Python that compiles;
nothing is run): no card image and no boot loader. Nothing is signed, uploaded or downloaded here.
"""
import argparse
import contextlib
import hashlib
import os
import re
import stat
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCE = os.path.join(HERE, 'x6200_sd_recovery.py')
SOURCE_IN_REPO = 'tools/x6200_sd_recovery/x6200_sd_recovery.py'
VERSION = re.compile(r'v[0-9]+\.[0-9]+\.[0-9]+\Z')
LIMIT = 256 << 10


class Refused(Exception):
    """No asset was made."""


def asset_name(version):
    return 'OpenX6X00-x6200-sd-recovery-%s.py' % version


def git_blob(data):
    return hashlib.sha1(b'blob %d\0' % len(data) + data).hexdigest()


def read_source(source):
    st = os.lstat(source)
    if not stat.S_ISREG(st.st_mode):
        raise Refused('%s: not a regular file' % source)
    with open(source, 'rb') as f:
        data = f.read(LIMIT + 1)
    if len(data) > LIMIT:
        raise Refused('%s: over %d bytes, not the script' % (source, LIMIT))
    if b'\0' in data or b'\r' in data:
        raise Refused('%s: NUL or CR bytes, not the script' % source)
    try:
        text = data.decode('utf-8')
    except UnicodeDecodeError:
        raise Refused('%s: not UTF-8 text' % source)
    if not text.startswith('#!/usr/bin/env python3\n# SPDX-License-Identifier: LGPL-2.1-or-later\n'):
        raise Refused('%s: does not start as the script does' % source)
    try:
        compile(text, source, 'exec')
    except (SyntaxError, ValueError) as exc:
        raise Refused('%s: does not compile (%s)' % (source, exc))
    return data


def build(version, out_dir, source=SOURCE):
    if not VERSION.match(version):
        raise Refused('version %r: a release tag such as v0.3.16' % version)
    if not os.path.isdir(out_dir):
        raise Refused('%s: no such folder' % out_dir)
    data = read_source(source)
    name = asset_name(version)
    path = os.path.join(out_dir, name)
    if os.path.lexists(path):
        raise Refused('%s exists: never written over' % path)
    fd, temp = tempfile.mkstemp(prefix='.%s.' % name, suffix='.partial', dir=out_dir)
    try:
        with os.fdopen(fd, 'wb') as f:
            f.write(data)
            f.flush()
            if hasattr(os, 'fchmod'):
                os.fchmod(f.fileno(), 0o644)
            os.fsync(f.fileno())
        try:
            os.link(temp, path)  # never replaces a file; no rename instead, which would on Linux and macOS
        except FileExistsError:
            raise Refused('%s exists: never written over' % path)
        except OSError as exc:
            raise Refused('%s could not be given its name by a hard link (%s): make the asset in a folder on a file '
                          'system with hard links, not FAT or exFAT' % (path, exc.strerror or exc))
    finally:
        with contextlib.suppress(OSError):
            os.unlink(temp)
    return path, hashlib.sha256(data).hexdigest(), git_blob(data), len(data)


def main(argv=None):
    parser = argparse.ArgumentParser(prog='package.py', description=__doc__.split('\n\n')[0],
                                     epilog='\n\n'.join(__doc__.split('\n\n')[1:]),
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--version', required=True, help='the release tag, v<major>.<minor>.<patch>')
    parser.add_argument('--out-dir', required=True, help='an existing folder for the asset')
    args = parser.parse_args(argv)
    try:
        path, digest, blob, size = build(args.version, args.out_dir)
    except (Refused, OSError) as exc:
        print('No asset made: %s' % exc, file=sys.stderr)
        return 1
    print('asset    %s\nsource   %s (this checkout: %s)\nsize     %d bytes\nsha256   %s\ngit blob %s\n'
          'check    git rev-parse %s:%s  # must print the git blob above'
          % (path, SOURCE_IN_REPO, SOURCE, size, digest, blob, args.version, SOURCE_IN_REPO), file=sys.stderr)
    print('%s  %s' % (digest, os.path.basename(path)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
