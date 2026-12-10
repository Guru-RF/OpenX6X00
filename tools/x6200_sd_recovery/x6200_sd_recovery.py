#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Makes, on a PC, an OpenX6X00 X6200 card image with Xiegu's boot loader (issue #47).

Optional and for the X6200 only: for a radio that stays dark with the official OpenX6X00 card in. It is not the
default fix and not an OpenX6X00 release image. You make it from two downloads of your own, and it stays with you:
it holds Xiegu's boot loader, which OpenX6X00 does not pass on. Do not share it.

    python3 x6200_sd_recovery.py --sums SHA256SUMS --release-zip OpenX6X00-x6200-v<version>-sdcard.img.zip \\
        --xiegu-image sdcard.img [--out NEW.img]
    python3 x6200_sd_recovery.py --check-release --sums SHA256SUMS \\
        --release-zip OpenX6X00-x6200-v<version>-sdcard.img.zip

SHA256SUMS and the zip: from the same OpenX6X00 release page, the zip as downloaded (not unzipped; its file name
does not matter, its SHA-256 must be in SHA256SUMS under the X6200 card image's name). sdcard.img: unzipped from
Xiegu's X6200 1.0.8 update, build 260820001 (x6200udimg-260820001.zip); no other file is taken, and there is no
option to take another. Do not write Xiegu's sdcard.img to a card and do not run Xiegu's updater for this.

The new image is the release's card image byte for byte, except [8 KiB, 1 MiB), the boot loader area before the
first partition: there Xiegu's boot loader (its eGON SPL and U-Boot 2017.11), then zeros. It is one new file, never
written over another file or to a device, and its SHA-256 is printed once it was read back. Make it in a folder on
the PC's own disk: the finished file gets its name by a hard link, which never replaces a file, and FAT or exFAT
(USB sticks, memory cards) have none. Then write it to a spare microSD card; keep your working card as it is.
Nothing is downloaded; no card, radio or internal memory is written. Python 3.8 or later, nothing to install. Exit
status: 0 made (or checked), 1 refused (nothing written), 2 wrong options. More, and how to go back:
https://github.com/Guru-RF/OpenX6X00/blob/main/tools/x6200_sd_recovery/README.md
"""
import argparse
import collections
import contextlib
import hashlib
import os
import re
import stat
import struct
import sys
import tempfile
import zipfile
import zlib

MIB = 1 << 20
SECTOR = 512
LOADER_START = 8192        # the eGON boot loader (SPL), where the boot ROM reads a card
PROPER_START = 40960       # U-Boot proper, a legacy uImage at sector 80
LOADER_LIMIT = MIB         # the first partition: the tool writes [LOADER_START, LOADER_LIMIT) and nothing else
IMAGE_MIN = 2 * MIB
IMAGE_MAX = 4 << 30
SUMS_MAX = 64 << 10
CHUNK = 4 << 20
BOARD = b'sun8i-r16-x6200'
FDTFILE = b'fdtfile=sun8i-r16-x6200.dtb\0'
EGON_MAGIC = b'eGON.BT0'
EGON_STAMP = 0x5F0A6C39
UIMAGE_MAGIC = 0x27051956
FAT_TYPES = (0x01, 0x04, 0x06, 0x0B, 0x0C, 0x0E)
ASSET = re.compile(r'OpenX6X00-x6200-(v[0-9]+\.[0-9]+\.[0-9]+(?:-[0-9A-Za-z]+(?:\.[0-9A-Za-z]+)*)?)'
                   r'-sdcard\.img\.zip\Z')
SUMS_LINE = re.compile(r'([0-9a-f]{64})  ([A-Za-z0-9][A-Za-z0-9._+-]*)\Z')

XieguLoader = collections.namedtuple('XieguLoader', 'model version build size sha256 end loader_sha256')
Release = collections.namedtuple('Release', 'name version zip_sha256 member info size')
Loader = collections.namedtuple('Loader', 'spl_length end')

# The Xiegu images whose boot loader the tool takes: the whole sdcard.img pinned by size and SHA-256, and its boot
# loader [8 KiB, end) by SHA-256. One entry only, the one an affected X6200 started from in issue #47. Another
# version comes in here by a reviewed change after its own cold-start series, never from the command line.
XIEGU_LOADERS = (
    XieguLoader('x6200', '1.0.8', '260820001', 856686592,
                'a968d2786d5003012bcc8485d287fcde93739e018b22aeb93a89dbc695d0bc3f', 455325,
                'ad980eb8aaaa01ef56abbbf87604513c404ee2b45d7425a8115edc2ab7b6220f'),
)
# Files people may give by mistake, refused with a word on what they are
KNOWN_OTHER = {
    '964922b39de625732a547eb4bce012bf09413e9093b6178bdca729409b741dc0':
        "Xiegu's X6100 1.2.0 sdcard.img: the X6100's boot loader, not the X6200's",
}
# (release zip SHA-256, Xiegu sdcard.img SHA-256): the SHA-256 of the image a radio started from, and what it did.
# A pair named here must give that image again, or nothing is written.
TESTED = {
    ('9397a6d04f872366f2782c0290b66733d5ce5977968a6d46a578118d72093b78',
     'a968d2786d5003012bcc8485d287fcde93739e018b22aeb93a89dbc695d0bc3f'):
        ('51d66f86a7b9a0782f16e9979811465d5104e97f88c0212b3a125830e3fecabc',
         'v0.3.15 with Xiegu 1.0.8: 10 of 10 cold starts on one affected X6200 (issue #47); '
         'one radio, not a result for every X6200'),
}


class Refused(Exception):
    """An input, or the place for the new image, is not what the tool takes. Nothing was written."""


def say(text):
    print(text, file=sys.stderr)


def takes():
    return ', '.join('Xiegu %s %s (build %s) sdcard.img' % (e.model.upper(), e.version, e.build)
                     for e in XIEGU_LOADERS) or 'none'


def open_input(path, what):
    """A regular file opened read-only. A link, folder, device or pipe is refused without being opened."""
    try:
        before = os.lstat(path)
    except FileNotFoundError:
        raise Refused('%s %s: no such file' % (what, path))
    except OSError as exc:
        raise Refused('%s %s: %s' % (what, path, exc.strerror or exc))
    if stat.S_ISLNK(before.st_mode):
        raise Refused('%s %s: a symbolic link; give the file itself' % (what, path))
    if not stat.S_ISREG(before.st_mode):
        raise Refused('%s %s: not a regular file (a folder, a device or a pipe)' % (what, path))
    flags = os.O_RDONLY | getattr(os, 'O_NOFOLLOW', 0) | getattr(os, 'O_NONBLOCK', 0) | getattr(os, 'O_BINARY', 0)
    f = os.fdopen(os.open(path, flags), 'rb')
    now = os.fstat(f.fileno())
    if not stat.S_ISREG(now.st_mode) or (os.name == 'posix' and
                                          (now.st_dev, now.st_ino) != (before.st_dev, before.st_ino)):
        f.close()
        raise Refused('%s %s: changed while it was opened' % (what, path))
    return f


def read_exact(f, size):
    data = bytearray()
    while len(data) < size:
        block = f.read(size - len(data))
        if not block:
            break
        data += block
    return bytes(data)


def sha256_of(f, size, what):
    f.seek(0)
    digest = hashlib.sha256()
    count = 0
    while True:
        block = f.read(CHUNK)
        if not block:
            break
        count += len(block)
        digest.update(block)
    if count != size:
        raise Refused('%s: %d bytes read, %d expected; it changed while it was read' % (what, count, size))
    return digest.hexdigest()


def read_sums(path):
    """The release's SHA256SUMS, lines as sha256sum writes them (LF or CRLF): {SHA-256: [names]}."""
    with open_input(path, 'SHA256SUMS') as f:
        data = f.read(SUMS_MAX + 1)
    if len(data) > SUMS_MAX:
        raise Refused('SHA256SUMS %s: too long for a release checksum list' % path)
    if not data:
        raise Refused('SHA256SUMS %s: empty' % path)
    try:
        text = data.decode('ascii')
    except UnicodeDecodeError:
        raise Refused('SHA256SUMS %s: not text as sha256sum writes it' % path)
    lines = text.split('\n')
    if lines[-1] == '':
        lines.pop()
    names, sums = set(), {}
    for number, line in enumerate(lines, 1):
        match = SUMS_LINE.match(line[:-1] if line.endswith('\r') else line)
        if not match:
            raise Refused('SHA256SUMS %s line %d: not "<SHA-256>  <file name>" as sha256sum writes it'
                          % (path, number))
        digest, name = match.groups()
        if name in names:
            raise Refused('SHA256SUMS %s line %d: %s listed twice' % (path, number, name))
        names.add(name)
        sums.setdefault(digest, []).append(name)
    say('SHA256SUMS %s: SHA-256 %s (the release page shows the same for its SHA256SUMS)'
        % (path, hashlib.sha256(data).hexdigest()))
    return sums


def open_release(sums_path, zip_path):
    """The release zip, known by its SHA-256 in SHA256SUMS: the X6200 card image's zip, with that image alone."""
    sums = read_sums(sums_path)
    f = open_input(zip_path, 'release zip')
    archive = None
    try:
        zip_size = os.fstat(f.fileno()).st_size
        if zip_size > IMAGE_MAX:
            raise Refused('release zip %s: %d bytes, over the size of any card image zip' % (zip_path, zip_size))
        digest = sha256_of(f, zip_size, zip_path)
        names = sums.get(digest)
        if not names:
            raise Refused('release zip %s: its SHA-256 %s is not in %s. Download both again from the same '
                          'release page (a cut download, another release, or not the published file)'
                          % (zip_path, digest, sums_path))
        if len(names) != 1:
            raise Refused('%s gives the zip\'s SHA-256 two names: %s' % (sums_path, ', '.join(names)))
        match = ASSET.match(names[0])
        if not match:
            raise Refused('release zip %s is %s by its SHA-256: not the X6200 card image '
                          '(OpenX6X00-x6200-v<version>-sdcard.img.zip)' % (zip_path, names[0]))
        member = names[0][:-len('.zip')]
        try:
            archive = zipfile.ZipFile(f)
        except (zipfile.BadZipFile, EOFError, ValueError, NotImplementedError) as exc:
            raise Refused('release zip %s: not a zip that can be read (%s)' % (zip_path, exc))
        infos = archive.infolist()
        if len(infos) != 1 or infos[0].filename != member:
            raise Refused('release zip %s: one member, %s, expected; it has %s'
                          % (zip_path, member, ', '.join(repr(i.filename) for i in infos[:4]) or 'none'))
        info = infos[0]
        if info.flag_bits & 0x1:
            raise Refused('release zip %s: its member is encrypted' % zip_path)
        if info.compress_type not in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED):
            raise Refused('release zip %s: compression method %d; the release zips use deflate'
                          % (zip_path, info.compress_type))
        if not IMAGE_MIN <= info.file_size <= IMAGE_MAX or info.file_size % SECTOR:
            raise Refused('release zip %s: unzipped size %d bytes; a card image is whole 512-byte sectors, '
                          '%d to %d bytes' % (zip_path, info.file_size, IMAGE_MIN, IMAGE_MAX))
        say('Release zip %s: %s, OpenX6X00 %s, SHA-256 %s as in SHA256SUMS'
            % (zip_path, names[0], match.group(1), digest))
        return f, archive, Release(names[0], match.group(1), digest, member, info, info.file_size)
    except BaseException:
        if archive is not None:
            archive.close()
        f.close()
        raise


def check_partitions(head, size, what):
    """The MBR partition table: every partition at 1 MiB or later and inside the image, none overlapping; the
    first the bootable FAT partition the boot script is read from (fatload mmc 0:1)."""
    if head[510:512] != b'\x55\xaa':
        raise Refused('%s: no partition table (MBR) at its start' % what)
    parts = []
    for index in range(4):
        entry = head[446 + 16 * index:462 + 16 * index]
        status, ptype = entry[0], entry[4]
        start, count = struct.unpack_from('<II', entry, 8)
        if ptype == 0:
            if any(entry):
                raise Refused('%s: partition %d has no type but is not empty' % (what, index + 1))
            continue
        if ptype == 0xEE:
            raise Refused('%s: a GPT disk; OpenX6X00 card images have an MBR partition table' % what)
        if ptype in (0x05, 0x0F, 0x85) or status not in (0x00, 0x80) or count == 0:
            raise Refused('%s: partition %d is not a primary partition of an OpenX6X00 card' % (what, index + 1))
        if start * SECTOR < LOADER_LIMIT:
            raise Refused('%s: partition %d starts below 1 MiB, in the boot loader area' % (what, index + 1))
        if (start + count) * SECTOR > size:
            raise Refused('%s: partition %d ends past the end of the image (%d bytes)' % (what, index + 1, size))
        parts.append((start, start + count, index + 1, status, ptype))
    if not parts or parts[0][2] != 1 or parts[0][3] != 0x80 or parts[0][4] not in FAT_TYPES:
        raise Refused('%s: partition 1 is not the bootable FAT partition the boot script is read from' % what)
    parts.sort()
    for one, other in zip(parts, parts[1:]):
        if other[0] < one[1]:
            raise Refused('%s: partitions %d and %d overlap' % (what, one[2], other[2]))


def check_loader(head, what):
    """The boot loader in [8 KiB, 1 MiB): an eGON SPL for the X6200 (checksum, board name), 0xFF or zero padding up
    to 40 KiB, U-Boot as a legacy uImage (header and data CRC) ending below 1 MiB, its environment naming the
    X6200's device tree as its only fdtfile."""
    spl = head[LOADER_START:PROPER_START]
    if spl[4:12] != EGON_MAGIC:
        raise Refused('%s: no eGON boot loader at 8 KiB' % what)
    checksum, length = struct.unpack_from('<II', spl, 12)
    if not 64 <= length <= len(spl) or length % 4:
        raise Refused('%s: eGON boot loader of %d bytes does not fit before 40 KiB' % (what, length))
    words = bytearray(spl[:length])
    struct.pack_into('<I', words, 12, EGON_STAMP)
    if sum(struct.unpack('<%dI' % (length // 4), words)) & 0xFFFFFFFF != checksum:
        raise Refused('%s: the eGON boot loader\'s checksum is wrong' % what)
    name_at = struct.unpack_from('<I', spl, 32)[0]
    name_end = -1
    if spl[20:23] == b'SPL' and spl[23] >= 2 and 44 <= name_at < length:
        name_end = spl.find(b'\0', name_at, length)
    if name_end < 0:
        raise Refused('%s: its boot loader names no board' % what)
    board = spl[name_at:name_end]
    if board != BOARD:
        raise Refused('%s: its boot loader is for %s, not the X6200 (%s)'
                      % (what, board.decode('ascii', 'replace'), BOARD.decode()))
    gap = head[LOADER_START + length:PROPER_START]
    if gap.strip(b'\xff') and gap.strip(b'\0'):
        raise Refused('%s: unexpected bytes in the gap between the eGON boot loader and U-Boot' % what)
    header = head[PROPER_START:PROPER_START + 64]
    magic, header_crc, _, data_size, _, _, data_crc = struct.unpack_from('>7I', header)
    if magic != UIMAGE_MAGIC:
        raise Refused('%s: no U-Boot (legacy uImage) at 40 KiB' % what)
    if zlib.crc32(header[:4] + bytes(4) + header[8:]) != header_crc:
        raise Refused('%s: U-Boot\'s header CRC is wrong' % what)
    end = PROPER_START + 64 + data_size
    if end > LOADER_LIMIT:
        raise Refused('%s: U-Boot runs past 1 MiB, into the first partition' % what)
    data = head[PROPER_START + 64:end]
    if zlib.crc32(data) != data_crc:
        raise Refused('%s: U-Boot\'s data CRC is wrong' % what)
    if data.count(b'fdtfile=') != 1 or FDTFILE not in data:
        raise Refused('%s: U-Boot\'s environment does not name sun8i-r16-x6200.dtb as its only fdtfile' % what)
    return Loader(length, end)


def check_release_image(head, size, what):
    if len(head) != LOADER_LIMIT:
        raise Refused('%s: ends before 1 MiB' % what)
    check_partitions(head, size, what)
    loader = check_loader(head, what)
    if any(head[loader.end:LOADER_LIMIT]):
        raise Refused('%s: data behind the boot loader, below 1 MiB, that the new image would lose' % what)
    return loader


def read_xiegu(path):
    """The user's Xiegu sdcard.img: one of XIEGU_LOADERS by size and SHA-256; its boot loader [8 KiB, end)."""
    what = 'Xiegu image %s' % path
    with open_input(path, 'Xiegu image') as f:
        size = os.fstat(f.fileno()).st_size
        if f.read(4) == b'PK\x03\x04':
            raise Refused('%s is a zip: unzip sdcard.img from Xiegu\'s update zip and give that' % what)
        entries = [e for e in XIEGU_LOADERS if e.size == size]
        if not entries:
            raise Refused('%s: %d bytes, not a Xiegu image this tool takes (%s)' % (what, size, takes()))
        digest = sha256_of(f, size, path)
        if digest in KNOWN_OTHER:
            raise Refused('%s: %s' % (what, KNOWN_OTHER[digest]))
        entry = next((e for e in entries if e.sha256 == digest), None)
        if entry is None:
            raise Refused('%s: SHA-256 %s, not a Xiegu image this tool takes (%s)' % (what, digest, takes()))
        f.seek(0)
        head = read_exact(f, LOADER_LIMIT)
    if entry.model != 'x6200':
        raise Refused('%s: its allow-list entry is for the %s; this tool makes X6200 cards only' % (what, entry.model))
    loader = check_loader(head, what)
    payload = head[LOADER_START:loader.end]
    if loader.end != entry.end or hashlib.sha256(payload).hexdigest() != entry.loader_sha256:
        raise Refused('%s: its boot loader is not the one its allow-list entry names' % what)
    say('Xiegu image %s: Xiegu %s %s (build %s) sdcard.img, SHA-256 %s; its boot loader [%d, %d), SHA-256 %s'
        % (path, entry.model.upper(), entry.version, entry.build, digest, LOADER_START, loader.end,
           entry.loader_sha256))
    return entry, payload


def check_out(path):
    """The new image's place: nothing there yet (no file, link, device, pipe or folder), in a folder that exists."""
    if os.path.lexists(path):
        raise Refused('%s exists: this tool never writes over a file or a device; give a new name' % path)
    folder = os.path.dirname(os.path.abspath(path))
    if not os.path.isdir(folder):
        raise Refused('%s: no folder %s' % (path, folder))
    return os.path.abspath(path)


class Discard:
    def write(self, data):
        return len(data)


def copy_stream(out, image, first, size, what):
    """Writes first, then the rest of the release image's stream, to out; the SHA-256 of all of it."""
    digest = hashlib.sha256(first)
    out.write(first)
    count = len(first)
    while True:
        block = image.read(CHUNK)
        if not block:
            break
        count += len(block)
        if count > size:
            raise Refused('%s: longer than the %d bytes its zip names' % (what, size))
        digest.update(block)
        out.write(block)
    if count != size:
        raise Refused('%s: ends after %d bytes; its zip names %d' % (what, count, size))
    return digest.hexdigest()


def compose_into(out, image, head, payload, size, what):
    """The new image: [0, 8 KiB) as in the release, Xiegu's boot loader, zeros to 1 MiB, then the release image
    from 1 MiB to its end as it is."""
    first = head[:LOADER_START] + payload + bytes(LOADER_LIMIT - LOADER_START - len(payload))
    return copy_stream(out, image, first, size, what)


def sync_folder(folder):
    if os.name != 'posix':
        return
    with contextlib.suppress(OSError):
        fd = os.open(folder, os.O_RDONLY | getattr(os, 'O_DIRECTORY', 0))
        try:
            os.fsync(fd)
        finally:
            os.close(fd)


def place(temp, path):
    """Gives the finished file its name by a hard link, on every system, and by nothing else. A link never
    replaces a file: one of that name made meanwhile, by anyone, makes it fail and is left as it is. No rename
    instead, not even after a look: on Linux and macOS a rename replaces a file made after the look. A folder whose
    file system has no hard links (FAT, exFAT, some network folders) is refused, with what to do."""
    try:
        os.link(temp, path)
    except FileExistsError:
        raise Refused('%s appeared while the image was made; it is left as it is' % path)
    except OSError as exc:
        raise Refused('%s could not be given its name by a hard link (%s). The tool names a finished image only '
                      'that way, so that it can never replace a file, and FAT or exFAT (USB sticks, memory cards) '
                      'and some network folders have no hard links. Make the image in a folder on the PC\'s own '
                      'disk (NTFS on Windows, APFS on a Mac, ext4, btrfs or xfs on Linux), or name one with --out, '
                      'then write it to the spare card from there' % (path, exc.strerror or exc))
    with contextlib.suppress(OSError):
        os.unlink(temp)
    sync_folder(os.path.dirname(path))


def write_new(path, image, head, payload, release, entry, what):
    """The new image in a hidden .partial file beside path, read back, then named path. On any error the .partial
    file is removed: a file named path is always a whole, checked image."""
    folder, name = os.path.split(path)
    fd, temp = tempfile.mkstemp(prefix='.%s.' % name, suffix='.partial', dir=folder)
    try:
        with os.fdopen(fd, 'wb') as out:
            digest = compose_into(out, image, head, payload, release.size, what)
            out.flush()
            if hasattr(os, 'fchmod'):
                mask = os.umask(0o022)
                os.umask(mask)
                os.fchmod(out.fileno(), 0o666 & ~mask)
            os.fsync(out.fileno())
        with open_input(temp, 'new image') as back:
            if sha256_of(back, release.size, temp) != digest:
                raise Refused('the new image read back from %s is not what was written' % folder)
        tested = TESTED.get((release.zip_sha256, entry.sha256))
        if tested and tested[0] != digest:
            raise Refused('its SHA-256 %s is not that of the image tested on a radio, %s' % (digest, tested[0]))
        place(temp, path)
    except BaseException:
        with contextlib.suppress(OSError):
            os.unlink(temp)
        raise
    return digest, tested


def make(sums_path, zip_path, xiegu_path, out_path=None):
    if out_path is not None:
        out_path = check_out(out_path)
    f, archive, release = open_release(sums_path, zip_path)
    with f, archive:
        entry, payload = read_xiegu(xiegu_path)
        if out_path is None:
            out_path = check_out('OpenX6X00-x6200-%s-sdcard-xiegu-%s-loader.img' % (release.version, entry.version))
        what = 'release image %s' % release.member
        try:
            with archive.open(release.info) as image:
                head = read_exact(image, LOADER_LIMIT)
                check_release_image(head, release.size, what)
                say('Release image %s: partition table, X6200 boot loader (%s), fdtfile=sun8i-r16-x6200.dtb: OK'
                    % (release.member, BOARD.decode()))
                say('Writing %s ...' % out_path)
                digest, tested = write_new(out_path, image, head, payload, release, entry, what)
        except (zipfile.BadZipFile, zlib.error, EOFError) as exc:
            raise Refused('release zip %s: %s' % (zip_path, exc))
    return out_path, digest, release, entry, tested


def check_release(sums_path, zip_path):
    f, archive, release = open_release(sums_path, zip_path)
    with f, archive:
        what = 'release image %s' % release.member
        try:
            with archive.open(release.info) as image:
                head = read_exact(image, LOADER_LIMIT)
                check_release_image(head, release.size, what)
                digest = copy_stream(Discard(), image, head, release.size, what)
        except (zipfile.BadZipFile, zlib.error, EOFError) as exc:
            raise Refused('release zip %s: %s' % (zip_path, exc))
    return release, digest


def main(argv=None):
    parser = argparse.ArgumentParser(
        prog='x6200_sd_recovery.py', description=__doc__.split('\n\n')[0],
        epilog='\n\n'.join(__doc__.split('\n\n')[1:]), formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--sums', required=True, metavar='SHA256SUMS', help='the release\'s SHA256SUMS')
    parser.add_argument('--release-zip', required=True, metavar='ZIP',
                        help='OpenX6X00-x6200-v<version>-sdcard.img.zip as downloaded from the same release')
    parser.add_argument('--xiegu-image', metavar='sdcard.img',
                        help='sdcard.img unzipped from Xiegu\'s X6200 1.0.8 update (build 260820001)')
    parser.add_argument('--out', metavar='NEW.img', help='the new image, a name not in use, in a folder on the '
                        'PC\'s own disk (default: OpenX6X00-x6200-v<version>-sdcard-xiegu-1.0.8-loader.img here)')
    parser.add_argument('--check-release', action='store_true',
                        help='check the release zip against SHA256SUMS and unzip it to nowhere; nothing written')
    args = parser.parse_args(argv)
    if args.check_release and (args.xiegu_image or args.out):
        parser.error('--check-release takes --sums and --release-zip only')
    if not args.check_release and not args.xiegu_image:
        parser.error('--xiegu-image is needed to make an image (or --check-release, to check the release zip)')
    try:
        if args.check_release:
            try:
                release, digest = check_release(args.sums, args.release_zip)
            except (Refused, OSError) as exc:
                say('Release zip refused: %s' % exc)
                return 1
            say('OK: %s holds the X6200 card image of OpenX6X00 %s; nothing was written'
                % (release.name, release.version))
            print('%s  %s' % (digest, release.member))
            return 0
        out, digest, release, entry, tested = make(args.sums, args.release_zip, args.xiegu_image, args.out)
    except (Refused, OSError) as exc:
        say('No image made: %s' % exc)
        return 1
    except KeyboardInterrupt:
        say('Stopped: no image made')
        return 130
    say('Made %s: OpenX6X00 %s for the X6200, with the boot loader of Xiegu X6200 %s (build %s) at [%d, %d), '
        'zeros up to 1 MiB, every other byte as in the release image.'
        % (out, release.version, entry.version, entry.build, LOADER_START, entry.end))
    if tested:
        say('This is the image tested on a radio: %s.' % tested[1])
    else:
        say('No radio has started this exact image for OpenX6X00 yet: please report your cold starts in issue #47.')
    say('Write it to a spare microSD card (balenaEtcher, which verifies what it wrote). Keep your working card.\n'
        'Do not share this file or attach it to an issue: it holds Xiegu\'s boot loader. Its SHA-256:')
    print('%s  %s' % (digest, os.path.basename(out)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
