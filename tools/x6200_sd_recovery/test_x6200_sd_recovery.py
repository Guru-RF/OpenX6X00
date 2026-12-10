#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Host test of the X6200 SD recovery tool (x6200_sd_recovery.py, issue #47) and of its release asset (package.py).
See the Makefile:

    make          (python3 -I -B test_x6200_sd_recovery.py [-v])

Offline and without any Xiegu or OpenX6X00 image: every image here is made by the test, a few MiB, with the
headers the tool reads (partition table, eGON boot loader with its board name, U-Boot's uImage with fdtfile=) and
random bytes everywhere else. The tool's Xiegu allow-list is swapped for one entry naming the test's own donor.

1. A card image is made: [0, 8 KiB) and [1 MiB, end) as in the release image, the donor's boot loader at
   [8 KiB, its end), zeros up to 1 MiB; the SHA-256 printed is the file's; nothing else is left in the folder; the
   same inputs give the same bytes; without --out the name says the release and Xiegu's version.
2. The release zip: its SHA-256 must be in SHA256SUMS under the X6200 card image's name, whatever the file is
   called; one member, named as the asset; a damaged, cut or mis-sized zip, two members, another name, an
   encrypted or folder member, sizes out of bounds: refused, nothing written.
3. SHA256SUMS: malformed, a name twice, the zip under another asset's name (the X6100's, the update bundle's).
4. The release image: an X6100 boot loader or fdtfile, a partition below 1 MiB or past the end, a GPT, no
   partition table, data behind the boot loader, a bad eGON checksum or uImage CRC: refused.
5. The Xiegu image: one byte changed, cut short, the zip instead of sdcard.img, the X6100's, a release image; an
   allow-list entry that does not describe its own bytes (another board, another end) is refused too.
6. Paths: a symbolic link, a folder, a pipe or a device as input; an output that exists (file, link, pipe,
   folder) or whose folder does not: refused, and none of them touched.
7. Placing the file: only by a hard link, which never replaces a file. A file system without hard links (FAT,
   exFAT) is refused with what to do instead, and never renamed onto (a rename replaces a file made after the last
   look); an ordinary file of that name made meanwhile is kept, the image not.
8. A pair in TESTED must give its known image, or nothing is written. The real allow-list and TESTED are pinned.
9. --check-release: the release zip alone, nothing written.
10. package.py: the release asset is the script byte for byte, the same twice, text only, with its git blob id;
    it never writes over a file: by a hard link only, never a rename, and an asset made meanwhile is kept.
"""
import contextlib
import errno
import hashlib
import importlib.util
import io
import os
import random
import shutil
import stat
import struct
import subprocess
import sys
import tempfile
import unittest
import warnings
import zipfile
import zlib
from unittest import mock

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, 'x6200_sd_recovery.py')


def load(name):
    spec = importlib.util.spec_from_file_location(name, os.path.join(HERE, name + '.py'))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


R = load('x6200_sd_recovery')
P = load('package')

MIB = 1 << 20
X6200, X6100 = 'sun8i-r16-x6200', 'sun8i-r16-x6100'
VERSION = 'v9.8.7'
ASSET = 'OpenX6X00-x6200-%s-sdcard.img.zip' % VERSION
MEMBER = ASSET[:-4]
WHEN = (2026, 12, 10, 2, 39, 0)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def rnd(seed, n):
    return random.Random(seed).randbytes(n)


def egon(board, seed, length=24576):
    """An eGON boot loader as mksunxiboot writes it: checksum, "SPL" v2 signature, board name at 0x2c."""
    b = bytearray(rnd(seed, length))
    b[0:12] = bytes.fromhex('160000ea') + b'eGON.BT0'
    struct.pack_into('<II4sIII', b, 12, 0x5F0A6C39, length, b'SPL\x02', 0, 0, 0x2c)
    name = board.encode() + b'\0'
    b[0x2c:0x2c + len(name)] = name
    struct.pack_into('<I', b, 12, sum(struct.unpack('<%dI' % (length // 4), b)) & 0xFFFFFFFF)
    return bytes(b)


def uimage(data):
    head = bytearray(struct.pack('>7I4B32s', 0x27051956, 0, 0, len(data), 0x4A000000, 0x4A000000,
                                 zlib.crc32(data), 17, 2, 5, 0, b'U-Boot test'))
    struct.pack_into('>I', head, 4, zlib.crc32(head))
    return bytes(head) + data


def boot_area(board=X6200, fdt=X6200, seed=1, proper=180000, behind=b''):
    """[0, 1 MiB) of a card: zeros, the boot loader at 8 KiB, 0xFF up to 40 KiB, U-Boot's uImage, zeros."""
    area = bytearray(MIB)
    spl = egon(board, seed)
    area[8192:8192 + len(spl)] = spl
    area[8192 + len(spl):40960] = b'\xff' * (40960 - 8192 - len(spl))
    env = b'\0bootcmd=run distro_bootcmd\0fdtfile=' + fdt.encode() + b'.dtb\0bootdelay=2\0\0'
    image = uimage(rnd(seed + 1, proper - len(env)) + env)
    area[40960:40960 + len(image)] = image
    end = 40960 + len(image)
    area[end:end + len(behind)] = behind
    return area, end


def mbr(parts, signature=b'\x55\xaa'):
    table = bytearray(512)
    for i, (status, ptype, start, count) in enumerate(parts):
        struct.pack_into('<B3xB3xII', table, 446 + 16 * i, status, ptype, start, count)
    table[510:512] = signature
    return bytes(table)


def card(size=3 * MIB, parts=None, seed=10, signature=b'\x55\xaa', **area):
    if parts is None:
        parts = [(0x80, 0x0C, 2048, 2048), (0, 0x83, 4096, size // 512 - 4096)]
    img = bytearray(rnd(seed, size))
    head, end = boot_area(seed=seed, **area)
    img[:MIB] = head
    img[:512] = mbr(parts, signature)
    return bytes(img), end


def donor_card(board=X6200, fdt=X6200, size=2 * MIB + 7 * 512, seed=20):
    """Like Xiegu's sdcard.img: its own partitions, its own bytes behind the boot loader (they are not copied)."""
    return card(size=size, seed=seed, board=board, fdt=fdt, proper=150001, behind=rnd(seed + 5, 4096),
                parts=[(0x80, 0x0C, 2048, 1024), (0, 0x83, 3072, size // 512 - 3072)])


def capture(main, argv):
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        try:
            rc = main(list(argv))
        except SystemExit as exc:
            rc = exc.code
    return rc, out.getvalue(), err.getvalue()


class Base(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix='x6200-recovery-')
        self.addCleanup(shutil.rmtree, self.tmp)
        self.base, self.base_end = card()
        self.donor, self.donor_end = donor_card()
        self.entry = R.XieguLoader('x6200', '9.9.9', 'test', len(self.donor), sha(self.donor), self.donor_end,
                                   sha(self.donor[8192:self.donor_end]))
        for name, value in (('XIEGU_LOADERS', (self.entry,)), ('TESTED', {}), ('KNOWN_OTHER', {})):
            patcher = mock.patch.object(R, name, value)
            patcher.start()
            self.addCleanup(patcher.stop)
        self.zip = self.zip_file([(MEMBER, self.base)])
        self.sums = self.sums_for(self.zip, extra=['%s  OpenX6X00-x6200-%s-update.tar.gz' % ('1' * 64, VERSION),
                                                   '%s  OpenX6X00-x6100-%s-sdcard.img.zip' % ('2' * 64, VERSION)])
        self.xiegu = self.write('sdcard.img', self.donor)
        self.out_dir = os.path.join(self.tmp, 'out')
        os.mkdir(self.out_dir)
        self.out = os.path.join(self.out_dir, 'new.img')

    def fresh(self, name):  # a case's file, again for the next case in the same test
        path = os.path.join(self.tmp, name)
        if os.path.lexists(path):
            os.unlink(path)
        return path

    def write(self, name, data):
        path = self.fresh(name)
        with open(path, 'xb') as f:
            f.write(data)
        return path

    def zip_file(self, members, method=zipfile.ZIP_DEFLATED, file='release.zip'):
        path = self.fresh(file)
        with warnings.catch_warnings():
            warnings.simplefilter('ignore')  # "Duplicate name"
            with zipfile.ZipFile(path, 'x') as z:
                for member, data in members:
                    z.writestr(zipfile.ZipInfo(member, WHEN), data, compress_type=method)
        return path

    def sums_for(self, path, name=ASSET, extra=(), file='SHA256SUMS'):
        with open(path, 'rb') as f:
            lines = ['%s  %s' % (sha(f.read()), name)] + list(extra)
        return self.write(file, ('\n'.join(lines) + '\n').encode())

    def make(self, sums=None, zip_=None, xiegu=None, out=None):
        return capture(R.main, ['--sums', sums or self.sums, '--release-zip', zip_ or self.zip,
                                '--xiegu-image', xiegu or self.xiegu, '--out', out or self.out])

    def expected(self):
        payload = self.donor[8192:self.donor_end]
        return self.base[:8192] + payload + bytes(MIB - 8192 - len(payload)) + self.base[MIB:]

    def made(self, path=None):
        with open(path or self.out, 'rb') as f:
            return f.read()

    def refused(self, result, *words):
        rc, out, err = result
        self.assertEqual(rc, 1, err)
        self.assertEqual(out, '')
        self.assertIn('No image made', err)
        for word in words:
            self.assertIn(word, err)
        self.assertEqual(os.listdir(self.out_dir), [])


class Make(Base):
    def test_makes_the_card_image(self):
        rc, out, err = self.make()
        self.assertEqual(rc, 0, err)
        made = self.made()
        self.assertEqual(made, self.expected())
        self.assertEqual(out, '%s  new.img\n' % sha(made))
        self.assertEqual(os.listdir(self.out_dir), ['new.img'])
        self.assertTrue(stat.S_ISREG(os.lstat(self.out).st_mode))
        self.assertIn('9.9.9', err)

    def test_ranges(self):
        self.assertEqual(self.make()[0], 0)
        made = self.made()
        self.assertEqual(len(made), len(self.base))
        self.assertEqual(made[:8192], self.base[:8192])        # partition table, and the gap before the loader
        self.assertEqual(made[MIB:], self.base[MIB:])          # every partition
        self.assertEqual(made[8192:self.donor_end], self.donor[8192:self.donor_end])
        self.assertFalse(any(made[self.donor_end:MIB]))
        self.assertTrue(any(self.donor[self.donor_end:MIB]))   # what Xiegu has behind its loader is not copied

    def test_same_inputs_same_bytes(self):
        self.assertEqual(self.make()[0], 0)
        again = os.path.join(self.out_dir, 'again.img')
        rc, out, err = self.make(out=again)
        self.assertEqual(rc, 0, err)
        self.assertEqual(self.made(), self.made(again))
        self.assertEqual(sorted(os.listdir(self.out_dir)), ['again.img', 'new.img'])

    def test_default_name(self):
        cwd = os.getcwd()
        os.chdir(self.out_dir)
        self.addCleanup(os.chdir, cwd)
        rc, out, err = capture(R.main, ['--sums', self.sums, '--release-zip', self.zip, '--xiegu-image', self.xiegu])
        self.assertEqual(rc, 0, err)
        name = 'OpenX6X00-x6200-v9.8.7-sdcard-xiegu-9.9.9-loader.img'
        self.assertEqual(os.listdir(self.out_dir), [name])
        self.assertEqual(out, '%s  %s\n' % (sha(self.expected()), name))

    def test_stored_zip_any_file_name_crlf(self):
        # zip -0; a browser's "(1)" in the name (the checksum names the asset); SHA256SUMS saved with CRLF
        z = self.zip_file([(MEMBER, self.base)], method=zipfile.ZIP_STORED, file='download (1).zip')
        sums = self.sums_for(z, file='SUMS.crlf')
        with open(sums, 'rb') as f:
            crlf = f.read().replace(b'\n', b'\r\n')
        os.unlink(sums)
        rc, out, err = self.make(sums=self.write('SUMS.crlf', crlf), zip_=z)
        self.assertEqual(rc, 0, err)
        self.assertEqual(self.made(), self.expected())


class ReleaseZip(Base):
    def case(self, members, name=ASSET, method=zipfile.ZIP_DEFLATED, mutate=None):
        z = self.zip_file(members, method=method, file='case.zip')
        if mutate:
            with open(z, 'rb') as f:
                data = bytearray(f.read())
            mutate(data)
            os.unlink(z)
            z = self.write('case.zip', bytes(data))
        return self.make(sums=self.sums_for(z, name=name, file='SUMS.case'), zip_=z)

    def test_not_in_sums(self):
        self.refused(self.make(sums=self.write('S', ('%s  %s\n' % ('0' * 64, ASSET)).encode())), 'not in')

    def test_damaged(self):
        def flip(data):
            data[len(data) // 2] ^= 0x55
        self.refused(self.case([(MEMBER, self.base)], mutate=flip))

    def test_cut(self):
        self.refused(self.case([(MEMBER, self.base)], mutate=lambda data: data.__delitem__(slice(-100, None))))

    def test_cut_image_inside(self):
        self.refused(self.case([(MEMBER, self.base[:2 * MIB])]), 'partition')

    def test_declared_size_larger(self):
        def grow(data):  # local header and central directory both say 512 bytes more than the stream holds
            size = len(self.base) + 512
            struct.pack_into('<I', data, 22, size)
            struct.pack_into('<I', data, data.rfind(b'PK\x01\x02') + 24, size)
        self.refused(self.case([(MEMBER, self.base)], method=zipfile.ZIP_DEFLATED, mutate=grow))

    def test_declared_size_smaller(self):
        def shrink(data):
            size = len(self.base) - 512
            struct.pack_into('<I', data, 22, size)
            struct.pack_into('<I', data, data.rfind(b'PK\x01\x02') + 24, size)
        self.refused(self.case([(MEMBER, self.base)], mutate=shrink))

    def test_two_members_same_name(self):
        self.refused(self.case([(MEMBER, self.base), (MEMBER, self.base)]), 'member')

    def test_extra_member(self):
        self.refused(self.case([(MEMBER, self.base), ('README.txt', b'x')]), 'member')

    def test_member_named_for_x6100(self):
        self.refused(self.case([('OpenX6X00-x6100-v9.8.7-sdcard.img', self.base)]), 'member')

    def test_member_of_another_version(self):
        self.refused(self.case([('OpenX6X00-x6200-v9.8.6-sdcard.img', self.base)]), 'member')

    def test_folder_member(self):
        self.refused(self.case([(MEMBER + '/', b'')]), 'member')

    def test_encrypted_member(self):
        def encrypted(data):
            data[6] |= 1
            data[data.rfind(b'PK\x01\x02') + 8] |= 1
        self.refused(self.case([(MEMBER, self.base)], mutate=encrypted), 'encrypted')

    def test_too_large(self):
        with mock.patch.object(R, 'IMAGE_MAX', 2 * MIB):
            self.refused(self.make(), 'size')

    def test_too_small(self):
        self.refused(self.case([(MEMBER, self.base[:MIB])]), 'size')

    def test_not_a_zip(self):
        z = self.write('fake.zip', b'\x1f\x8b' + rnd(3, 5000))
        self.refused(self.make(sums=self.sums_for(z, file='SUMS.fake'), zip_=z), 'zip')


class Sums(Base):
    def with_sums(self, text):
        return self.make(sums=self.write('SUMS.case', text if isinstance(text, bytes) else text.encode()))

    def line(self, name=ASSET):
        with open(self.zip, 'rb') as f:
            return '%s  %s\n' % (sha(f.read()), name)

    def test_malformed(self):
        self.refused(self.with_sums(self.line().upper()), 'line 1')
        self.refused(self.with_sums(self.line() + 'abc  OpenX6X00-manual-v9.8.7.pdf\n'), 'line 2')
        self.refused(self.with_sums(self.line().replace('  ', ' ')), 'line 1')
        self.refused(self.with_sums(self.line().replace(ASSET, '../' + ASSET)), 'line 1')

    def test_name_twice(self):
        self.refused(self.with_sums(self.line() + '%s  %s\n' % ('3' * 64, ASSET)), 'twice')

    def test_zip_named_for_the_x6100(self):
        self.refused(self.with_sums(self.line('OpenX6X00-x6100-v9.8.7-sdcard.img.zip')), 'not the X6200')

    def test_zip_named_as_the_update(self):
        self.refused(self.with_sums(self.line('OpenX6X00-x6200-v9.8.7-update.tar.gz')), 'not the X6200')

    def test_same_checksum_two_names(self):
        self.refused(self.with_sums(self.line() + self.line('OpenX6X00-x6200-v9.8.8-sdcard.img.zip')), 'two names')

    def test_empty_long_binary(self):
        self.refused(self.with_sums(b''), 'empty')
        self.refused(self.with_sums(self.line() * 1 + '%s  x\n' % ('4' * 64) * 1000), 'long')
        self.refused(self.with_sums(b'\xff\xfe' + self.line().encode()), 'text')


class ReleaseImage(Base):
    def case(self, img):
        z = self.zip_file([(MEMBER, img)], file='case.zip')
        return self.make(sums=self.sums_for(z, file='SUMS.case'), zip_=z)

    def patched(self, offset, value):
        img = bytearray(self.base)
        img[offset:offset + len(value)] = value
        return bytes(img)

    def test_x6100_boot_loader(self):
        self.refused(self.case(card(board=X6100, fdt=X6100)[0]), X6100)
        self.refused(self.case(card(board=X6100)[0]), X6100)

    def test_x6100_fdtfile(self):
        self.refused(self.case(card(fdt=X6100)[0]), 'fdtfile')

    def test_two_fdtfiles(self):
        area, end = boot_area()
        data = bytearray(area[40960 + 64:end])
        data[data.find(b'bootdelay=2')] = ord('x')
        data += b'fdtfile=sun8i-r16-x6100.dtb\0'
        img = bytearray(self.base)
        img[40960:MIB] = (uimage(bytes(data)) + bytes(MIB))[:MIB - 40960]
        self.refused(self.case(bytes(img)), 'fdtfile')

    def test_partition_below_1mib(self):
        self.refused(self.case(card(parts=[(0x80, 0x0C, 1024, 2048), (0, 0x83, 4096, 2048)])[0]), 'partition')

    def test_partition_past_the_end(self):
        self.refused(self.case(card(parts=[(0x80, 0x0C, 2048, 2048), (0, 0x83, 4096, 2049)])[0]), 'partition')

    def test_overlapping_partitions(self):
        self.refused(self.case(card(parts=[(0x80, 0x0C, 2048, 2048), (0, 0x83, 4095, 2049)])[0]), 'partition')

    def test_first_partition_not_fat_boot(self):
        self.refused(self.case(card(parts=[(0, 0x0C, 2048, 2048), (0, 0x83, 4096, 2048)])[0]), 'partition')
        self.refused(self.case(card(parts=[(0x80, 0x83, 2048, 2048), (0, 0x83, 4096, 2048)])[0]), 'partition')

    def test_gpt(self):
        self.refused(self.case(card(parts=[(0, 0xEE, 1, 6143)])[0]), 'GPT')

    def test_no_partition_table(self):
        self.refused(self.case(card(signature=b'\0\0')[0]), 'partition table')

    def test_data_behind_the_boot_loader(self):
        self.refused(self.case(card(behind=b'\x01')[0]), 'behind')

    def test_data_in_the_gap(self):
        self.refused(self.case(self.patched(36000, b'\x00')), 'gap')

    def test_egon_checksum(self):
        self.refused(self.case(self.patched(8192 + 4000, b'\x00\x01')), 'checksum')

    def test_no_boot_loader(self):
        self.refused(self.case(self.patched(8192 + 4, b'eGON.XXX')), 'eGON')

    def test_uimage_header_crc(self):
        self.refused(self.case(self.patched(40960 + 40, b'X')), 'CRC')

    def test_uimage_data_crc(self):
        self.refused(self.case(self.patched(40960 + 64 + 100, b'\x00\x01\x02')), 'CRC')

    def test_uimage_past_1mib(self):
        img = bytearray(self.base)
        head = bytearray(img[40960:41024])
        struct.pack_into('>I', head, 12, MIB)
        struct.pack_into('>I', head, 4, 0)
        struct.pack_into('>I', head, 4, zlib.crc32(head))
        img[40960:41024] = head
        self.refused(self.case(bytes(img)), '1 MiB')


class Xiegu(Base):
    def xiegu_case(self, data, name='case-sdcard.img'):
        return self.make(xiegu=self.write(name, data))

    def test_one_byte_changed(self):
        data = bytearray(self.donor)
        data[-1] ^= 1
        self.refused(self.xiegu_case(bytes(data)), 'Xiegu')

    def test_cut_short(self):
        self.refused(self.xiegu_case(self.donor[:-512]), 'Xiegu')

    def test_the_zip_instead(self):
        z = self.zip_file([('sdcard.img', self.donor)], file='x6200udimg.zip')
        self.refused(self.make(xiegu=z), 'unzip')

    def test_xiegu_x6100_image(self):
        other, _ = donor_card(board=X6100, fdt=X6100)
        with mock.patch.object(R, 'KNOWN_OTHER', {sha(other): "Xiegu's X6100 test image"}):
            self.refused(self.xiegu_case(other), 'X6100')

    def test_release_image_as_donor(self):
        self.refused(self.make(xiegu=self.write('base.img', self.base)), 'Xiegu')

    def test_entry_for_another_board(self):
        other, end = donor_card(board=X6100, fdt=X6100)
        entry = self.entry._replace(sha256=sha(other), size=len(other), end=end, loader_sha256=sha(other[8192:end]))
        with mock.patch.object(R, 'XIEGU_LOADERS', (entry,)):
            self.refused(self.xiegu_case(other), X6100)

    def test_entry_for_another_model(self):
        with mock.patch.object(R, 'XIEGU_LOADERS', (self.entry._replace(model='x6100'),)):
            self.refused(self.make(), 'x6100')

    def test_entry_with_another_end_or_loader(self):
        for entry in (self.entry._replace(end=self.donor_end + 1), self.entry._replace(loader_sha256='5' * 64)):
            with mock.patch.object(R, 'XIEGU_LOADERS', (entry,)):
                self.refused(self.make(), 'allow-list')


class Paths(Base):
    def state(self, path):
        st = os.lstat(path)
        data = None
        if stat.S_ISREG(st.st_mode):
            with open(path, 'rb') as f:
                data = sha(f.read())
        elif stat.S_ISLNK(st.st_mode):
            data = os.readlink(path)
        return st.st_mode, st.st_size, st.st_mtime_ns, data

    def test_symlinked_inputs(self):
        for which in ('sums', 'zip_', 'xiegu'):
            target = {'sums': self.sums, 'zip_': self.zip, 'xiegu': self.xiegu}[which]
            link = os.path.join(self.tmp, 'link-' + which)
            os.symlink(target, link)
            before = self.state(target), self.state(link)
            self.refused(self.make(**{which: link}), 'symbolic link')
            self.assertEqual((self.state(target), self.state(link)), before)

    def test_folder_pipe_device_inputs(self):
        pipe = os.path.join(self.tmp, 'pipe')
        os.mkfifo(pipe)
        for path in (self.out_dir, pipe, os.devnull):
            for which in ('sums', 'zip_', 'xiegu'):
                self.refused(self.make(**{which: path}), 'not a regular file')

    def test_missing_input(self):
        self.refused(self.make(xiegu=os.path.join(self.tmp, 'nothing.img')), 'no such file')

    def test_existing_outputs_untouched(self):
        target = self.write('mine.img', b'my own card image')
        pipe = os.path.join(self.tmp, 'pipe')
        os.mkfifo(pipe)
        for name, make in (('file', lambda p: shutil.copy(target, p)),
                           ('link', lambda p: os.symlink(target, p)),
                           ('dangling', lambda p: os.symlink(os.path.join(self.tmp, 'none.img'), p)),
                           ('pipe', lambda p: os.mkfifo(p)),
                           ('folder', os.mkdir)):
            out = os.path.join(self.out_dir, name)
            make(out)
            before = self.state(out), self.state(target)
            rc, stdout, err = self.make(out=out)
            self.assertEqual(rc, 1, err)
            self.assertIn('exists', err)
            self.assertEqual((self.state(out), self.state(target)), before)
            self.assertFalse(os.path.lexists(os.path.join(self.tmp, 'none.img')))
            self.assertEqual(stdout, '')
        self.assertEqual(sorted(os.listdir(self.out_dir)), ['dangling', 'file', 'folder', 'link', 'pipe'])

    def test_output_is_an_input(self):
        before = self.state(self.zip)
        rc, out, err = self.make(out=self.zip)
        self.assertEqual((rc, out), (1, ''))
        self.assertIn('exists', err)
        self.assertEqual(self.state(self.zip), before)

    def test_output_folder_missing(self):
        self.refused(self.make(out=os.path.join(self.tmp, 'no', 'new.img')), 'folder')
        self.refused(self.make(out=os.path.join(self.sums, 'new.img')), 'folder')


def rename_spy(calls, content):
    """os.rename that first makes an ordinary file at its target, as another program could between a last look
    and the rename; the real rename then replaces it on Linux and macOS. calls records each use."""
    real = os.rename

    def rename(src, dst, *args, **kwargs):
        calls.append(dst)
        with open(dst, 'xb') as f:
            f.write(content)
        return real(src, dst, *args, **kwargs)
    return rename


NO_LINKS = (PermissionError(errno.EPERM, 'Operation not permitted'),          # vfat and exfat on Linux
            OSError(errno.EOPNOTSUPP, 'Operation not supported'),
            OSError(errno.ENOSYS, 'Function not implemented'))


class Placing(Base):
    def test_without_hard_links_refused_never_renamed(self):
        renames = []
        for error in NO_LINKS:
            with mock.patch.object(os, 'link', side_effect=error), \
                    mock.patch.object(os, 'rename', side_effect=rename_spy(renames, b'mine')):
                self.refused(self.make(), 'hard link', "PC's own disk", '--out')
        self.assertEqual(renames, [])

    def test_without_hard_links_ordinary_output_kept(self):
        real = R.compose_into
        def compose_then_other_program(*args, **kwargs):
            digest = real(*args, **kwargs)
            with open(self.out, 'xb') as f:
                f.write(b'mine')
            return digest
        renames = []
        with mock.patch.object(R, 'compose_into', compose_then_other_program), \
                mock.patch.object(os, 'link', side_effect=NO_LINKS[0]), \
                mock.patch.object(os, 'rename', side_effect=rename_spy(renames, b'other')):
            rc, out, err = self.make()
        self.assertEqual((rc, out, renames), (1, '', []))
        self.assertIn('No image made', err)
        self.assertEqual(self.made(), b'mine')
        self.assertEqual(os.listdir(self.out_dir), ['new.img'])

    def test_ordinary_output_made_meanwhile_kept(self):
        # Real file system calls: another program makes an ordinary file of that name while the image is written;
        # the hard link fails on it (EEXIST), the file stays, the image goes.
        real = R.compose_into
        def compose_then_other_program(*args, **kwargs):
            digest = real(*args, **kwargs)
            with open(self.out, 'xb') as f:
                f.write(b'mine')
            return digest
        with mock.patch.object(R, 'compose_into', compose_then_other_program):
            rc, out, err = self.make()
        self.assertEqual((rc, out), (1, ''))
        self.assertIn('appeared', err)
        self.assertEqual(self.made(), b'mine')
        self.assertEqual(os.listdir(self.out_dir), ['new.img'])

    def check_intruder(self, error):
        def intruder(src, dst, *args, **kwargs):
            with open(dst, 'xb') as f:
                f.write(b'mine')
            raise error
        with mock.patch.object(os, 'link', side_effect=intruder):
            rc, out, err = self.make()
        self.assertEqual((rc, out), (1, ''))
        self.assertIn('No image made', err)
        self.assertEqual(self.made(), b'mine')
        self.assertEqual(os.listdir(self.out_dir), ['new.img'])

    def test_file_appears_meanwhile(self):
        self.check_intruder(FileExistsError(17, 'File exists'))

    def test_file_appears_meanwhile_without_hard_links(self):
        self.check_intruder(PermissionError(1, 'Operation not permitted'))

    def test_error_while_writing_leaves_nothing(self):
        real = R.compose_into
        def failing(*args, **kwargs):
            real(*args, **kwargs)
            raise OSError(28, 'No space left on device')
        with mock.patch.object(R, 'compose_into', failing):
            self.refused(self.make(), 'No space')


class Tested(Base):
    def key(self):
        with open(self.zip, 'rb') as f:
            return sha(f.read()), self.entry.sha256

    def test_known_pair_gives_its_image(self):
        with mock.patch.object(R, 'TESTED', {self.key(): (sha(self.expected()), 'test radio: 3 of 3 starts')}):
            rc, out, err = self.make()
        self.assertEqual(rc, 0, err)
        self.assertIn('test radio: 3 of 3 starts', err)

    def test_known_pair_other_image(self):
        with mock.patch.object(R, 'TESTED', {self.key(): ('6' * 64, 'test radio')}):
            self.refused(self.make(), 'tested')


class Pins(unittest.TestCase):
    """The real allow-list: Xiegu X6200 1.0.8 (260820001) only; the image a radio started in issue #47."""

    def test_allow_list(self):
        self.assertEqual(R.XIEGU_LOADERS, (R.XieguLoader(
            'x6200', '1.0.8', '260820001', 856686592,
            'a968d2786d5003012bcc8485d287fcde93739e018b22aeb93a89dbc695d0bc3f', 455325,
            'ad980eb8aaaa01ef56abbbf87604513c404ee2b45d7425a8115edc2ab7b6220f'),))

    def test_tested(self):
        self.assertEqual(R.TESTED, {
            ('9397a6d04f872366f2782c0290b66733d5ce5977968a6d46a578118d72093b78',
             'a968d2786d5003012bcc8485d287fcde93739e018b22aeb93a89dbc695d0bc3f'):
            ('51d66f86a7b9a0782f16e9979811465d5104e97f88c0212b3a125830e3fecabc', mock.ANY)})

    def test_x6100_refused_by_name(self):
        self.assertIn('964922b39de625732a547eb4bce012bf09413e9093b6178bdca729409b741dc0', R.KNOWN_OTHER)


class CheckRelease(Base):
    def test_release_alone(self):
        before = sorted(os.listdir(self.tmp))
        rc, out, err = capture(R.main, ['--check-release', '--sums', self.sums, '--release-zip', self.zip])
        self.assertEqual(rc, 0, err)
        self.assertIn('%s  %s' % (sha(self.base), MEMBER), out)
        self.assertIn(VERSION, err)
        self.assertEqual(sorted(os.listdir(self.tmp)), before)
        self.assertEqual(os.listdir(self.out_dir), [])

    def test_refused(self):
        z = self.zip_file([(MEMBER, card(board=X6100, fdt=X6100)[0])], file='x6100.zip')
        rc, out, err = capture(R.main, ['--check-release', '--sums', self.sums_for(z, file='S2'), '--release-zip', z])
        self.assertEqual((rc, out), (1, ''))
        self.assertIn(X6100, err)

    def test_usage(self):
        for argv in (['--check-release', '--sums', self.sums, '--release-zip', self.zip, '--xiegu-image', self.xiegu],
                     ['--check-release', '--sums', self.sums, '--release-zip', self.zip, '--out', self.out],
                     ['--sums', self.sums, '--release-zip', self.zip]):
            rc, out, err = capture(R.main, argv)
            self.assertEqual(rc, 2, err)
        self.assertEqual(os.listdir(self.out_dir), [])


class Cli(unittest.TestCase):
    def test_help_and_exit_code(self):
        run = [sys.executable, '-I', '-B', TOOL]
        r = subprocess.run(run + ['--help'], capture_output=True, text=True, timeout=60)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('X6200', r.stdout)
        with tempfile.TemporaryDirectory() as tmp:
            r = subprocess.run(run + ['--sums', os.path.join(tmp, 'a'), '--release-zip', os.path.join(tmp, 'b'),
                                      '--xiegu-image', os.path.join(tmp, 'c'), '--out', os.path.join(tmp, 'd')],
                               capture_output=True, text=True, timeout=60)
            self.assertEqual((r.returncode, r.stdout, os.listdir(tmp)), (1, '', []))
            self.assertIn('No image made', r.stderr)


class Package(unittest.TestCase):
    NAME = 'OpenX6X00-x6200-sd-recovery-v0.3.16.py'

    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix='x6200-recovery-pkg-')
        self.addCleanup(shutil.rmtree, self.tmp)
        with open(TOOL, 'rb') as f:
            self.source = f.read()

    def package(self, *argv):
        return capture(P.main, list(argv))

    def out_dir(self, name):
        path = os.path.join(self.tmp, name)
        os.mkdir(path)
        return path

    def test_asset_is_the_script(self):
        d = self.out_dir('one')
        rc, out, err = self.package('--version', 'v0.3.16', '--out-dir', d)
        self.assertEqual(rc, 0, err)
        self.assertEqual(os.listdir(d), [self.NAME])
        with open(os.path.join(d, self.NAME), 'rb') as f:
            asset = f.read()
        self.assertEqual(asset, self.source)
        self.assertEqual(out, '%s  %s\n' % (sha(self.source), self.NAME))
        blob = hashlib.sha1(b'blob %d\0' % len(self.source) + self.source).hexdigest()
        self.assertIn(blob, err)
        self.assertIn('tools/x6200_sd_recovery/x6200_sd_recovery.py', err)
        git = shutil.which('git')
        if git:
            r = subprocess.run([git, 'hash-object', '--no-filters', TOOL], capture_output=True, text=True, timeout=60)
            self.assertEqual(r.stdout.strip(), blob)
        # text only: no card or boot loader bytes can hide in it
        self.assertLess(len(asset), 256 << 10)
        self.assertNotIn(b'\0', asset)
        asset.decode('utf-8')

    def test_the_same_twice(self):
        results = []
        for name in ('a', 'b'):
            d = self.out_dir(name)
            rc, out, err = self.package('--version', 'v0.3.16', '--out-dir', d)
            self.assertEqual(rc, 0, err)
            with open(os.path.join(d, self.NAME), 'rb') as f:
                results.append((out, f.read()))
        self.assertEqual(results[0], results[1])

    def test_never_over_a_file(self):
        d = self.out_dir('old')
        path = os.path.join(d, self.NAME)
        with open(path, 'xb') as f:
            f.write(b'old')
        rc, out, err = self.package('--version', 'v0.3.16', '--out-dir', d)
        self.assertEqual((rc, out), (1, ''))
        self.assertIn('exists', err)
        with open(path, 'rb') as f:
            self.assertEqual(f.read(), b'old')
        self.assertEqual(os.listdir(d), [self.NAME])

    def test_without_hard_links_refused_never_renamed(self):
        d = self.out_dir('fat')
        renames = []
        for error in NO_LINKS:
            with mock.patch.object(os, 'link', side_effect=error), \
                    mock.patch.object(os, 'rename', side_effect=rename_spy(renames, b'old')):
                rc, out, err = self.package('--version', 'v0.3.16', '--out-dir', d)
            self.assertEqual((rc, out), (1, ''), err)
            self.assertIn('hard link', err)
            self.assertEqual(os.listdir(d), [])
        self.assertEqual(renames, [])

    def test_asset_made_meanwhile_kept(self):
        d = self.out_dir('race')
        path = os.path.join(d, self.NAME)
        real_link = os.link
        def other_program_then_link(src, dst, *args, **kwargs):
            with open(dst, 'xb') as f:
                f.write(b'old')
            return real_link(src, dst, *args, **kwargs)
        with mock.patch.object(os, 'link', side_effect=other_program_then_link):
            rc, out, err = self.package('--version', 'v0.3.16', '--out-dir', d)
        self.assertEqual((rc, out), (1, ''))
        self.assertIn('exists', err)
        with open(path, 'rb') as f:
            self.assertEqual(f.read(), b'old')
        self.assertEqual(os.listdir(d), [self.NAME])

    def test_refusals(self):
        d = self.out_dir('r')
        for version in ('0.3.16', 'v0.3', 'v0.3.16/x', 'latest'):
            rc, out, err = self.package('--version', version, '--out-dir', d)
            self.assertEqual((rc, out), (1, ''), version)
        rc, out, err = self.package('--version', 'v0.3.16', '--out-dir', os.path.join(self.tmp, 'none'))
        self.assertEqual((rc, out), (1, ''))
        for bad in (self.source + b'\0', b'\x89PNG\r\n' + self.source, self.source * 60):
            src = os.path.join(self.tmp, 'bad.py')
            with open(src, 'wb') as f:
                f.write(bad)
            with self.assertRaises(P.Refused):
                P.build('v0.3.16', d, source=src)
        self.assertEqual(os.listdir(d), [])


if __name__ == '__main__':
    unittest.main()
