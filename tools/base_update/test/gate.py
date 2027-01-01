#!/usr/bin/env python3
"""The two rules before a write (src/base_gate.h) through the writer itself, on this computer: base_flash.c against
simulated X6200 bases that say on I2C which version they run and send their application's packets, the external supply
in them (packets.py). Refused is exit 1 with the reason in the log, and not one byte to the base: no bootloader asked
for, so nothing erased. Written is the whole file, through a bootloader that answers as Xiegu's does (sim.py has the
ways that one fails). The files are stand-ins with the names and sizes of the real ones, let through by their sums in
place of the real ones'. flash.sh is run too, with a writer built before the rules, and with one that held an X6100 to
them. An X6100, which has neither, is sim6100.py's.

    gate.py CC STUB_DIR WORK_DIR

Prints a line for each scenario, "PASS ..." or "FAIL ...", and exits 0 or 1.

SPDX-License-Identifier: LGPL-2.1-or-later
"""
import hashlib
import multiprocessing
import os
import pty
import re
import select
import subprocess
import sys
import time
import tty

sys.dont_write_bytecode = True
import packets

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))      # tools/base_update
FLASH_C = open(os.path.join(HERE, 'base_flash.c'), encoding='utf-8').read()
OURS = re.search(r'#define BASE_OURS_VER +"(.*?)"',
                 open(os.path.join(HERE, '../../src/base_ours.h'), encoding='utf-8').read()).group(1)
UNKNOWN = 'a file nobody knows'
GOOD = 138                                                              # 13.8 V

# what is tried: (the version the base says on I2C, None: no answer; its supply in 0.1 V, packet by packet, None: it
# sends none; the file, by its version; what the base ran when the last write began, None: not known), and what comes of
# it: '' written, else the reason in the log
FIRST = 'older than Xiegu\'s 1.0.8, which has to be written first'
NO_VERSION = 'so Xiegu\'s 1.0.8 is the one file it takes'
LOW = 'refused: the external supply reads %s V'
SCENARIOS = {
    # the first rule
    '1.0.7 takes 1.0.8': (('1.0.7', [GOOD], '1.0.8', None), ''),
    '1.0.7 refuses ours': (('1.0.7', [GOOD], OURS, None), FIRST),
    "1.0.7 refuses Xiegu's 1.0.7": (('1.0.7', [GOOD], '1.0.7', None), FIRST),
    '1.0.7 refuses an unknown file': (('1.0.7', [GOOD], UNKNOWN, None), FIRST),
    '1.0.6 refuses ours': (('1.0.6', [GOOD], OURS, None), FIRST),
    'no version refuses ours': (('', [GOOD], OURS, None), NO_VERSION),
    '1.0.8 takes ours': (('1.0.8', [GOOD], OURS, None), ''),
    '1.0.8 takes 1.0.7': (('1.0.8', [GOOD], '1.0.7', None), ''),
    'ours takes ours': (('1.2.4-rfg1', [GOOD], OURS, None), ''),
    # the second, 1.0.8 no exception
    '12.9 V, ours': (('1.0.8', [129], OURS, None), LOW % '12.9'),
    '0.0 V, ours': (('1.0.8', [0], OURS, None), LOW % '0.0'),
    '12.9 V, 1.0.8': (('1.0.7', [129], '1.0.8', None), LOW % '12.9'),
    '0.0 V, 1.0.8': (('1.0.7', [0], '1.0.8', None), LOW % '0.0'),
    '13.0 V, ours': (('1.0.8', [130], OURS, None), ''),
    '13.8 V with a dip to 12.9 V': (('1.0.8', [GOOD] * 20 + [129], OURS, None), LOW % '12.9'),
    'no packets': (('1.0.8', None, OURS, None), 'refused: the base sent no reading of its external supply'),
    # a base older than 1.0.7, whose packets are longer
    '1.0.6 at 13.8 V': (('1.0.6', [GOOD], '1.0.8', None), ''),
    '1.0.6 at 0.0 V': (('1.0.6', [0], '1.0.8', None), LOW % '0.0'),
    # --recover (every run here has it): only a base with no application, which has no version and sends no packets,
    # is written without its supply read; by what it ran when the last write began, else 1.0.8 alone
    'nothing runs, 1.0.8': ((None, None, '1.0.8', None), ''),
    'nothing runs, ours': ((None, None, OURS, None), NO_VERSION),
    'nothing runs, 1.0.8 before, ours': ((None, None, OURS, '1.0.8'), ''),
    'nothing runs, 1.0.7 before, ours': ((None, None, OURS, '1.0.7'), FIRST),
    'no I2C, but packets at 0.0 V': ((None, [0], '1.0.8', None), LOW % '0.0'),
}


def standins(work):
    """base_flash.c with the sums of stand-ins in place of the real files' (and its copy's path), and their paths"""
    src, files = FLASH_C, {}
    for ver in ('1.0.8', '1.0.7', OURS, UNKNOWN):
        m = re.search(r'\{"(\S+) [^"]*",\s*"([0-9a-f]{64})", (\d+), "%s", MODEL_X6200' % re.escape(ver), FLASH_C)
        name, size = (m.group(1), int(m.group(3))) if m else ('mine.xgf', 262144)
        data = os.urandom(size)
        files[ver] = os.path.join(work, name)
        with open(files[ver], 'wb') as f:
            f.write(data)
        if m:
            src = src.replace(m.group(2), hashlib.sha256(data).hexdigest())
    path = os.path.join(work, 'base_flash.c')
    with open(path, 'w', encoding='utf-8') as f:
        f.write(src)
    return path, files


def read(fd, n, seconds):
    b, end = b'', time.time() + seconds
    while len(b) < n and select.select([fd], [], [], max(0, end - time.time()))[0]:
        b += os.read(fd, n - len(b))
    return b


def base(m, over, sends):
    """The base until over(): its application's packets, if it runs one, then from the first 'c' on its bootloader. What
    it was sent before that, and the file it took"""
    asked, data = b'', bytearray()
    if sends:
        def stop():
            nonlocal asked
            asked += read(m, 1, 0)
            return over() or b'c' in asked
        packets.until_read(m, sends, stop)
    while not over():
        b = read(m, 1, 0.1)
        asked += b
        if b == b'c':
            packets.put(m, b'y')
        elif b == b'r':
            packets.put(m, b'g')
        elif b == b'p':
            packets.put(m, b'g')
            time.sleep(0.2)
            packets.put(m, b'CC')
            while not over():
                b = read(m, 1, 0.1)
                if b == b'\x04':
                    packets.put(m, b'\x06')
                    break
                if b:
                    data += read(m, 1028, 5)[2:1026]
                    packets.put(m, b'\x06')
    return asked, bytes(data)


def run(name, cc, stub, work, src, files):
    (says, volts, ver, ran), reason = SCENARIOS[name]
    at = os.path.join(work, '%02d' % list(SCENARIOS).index(name))
    os.makedirs(at, exist_ok=True)
    path = {k: os.path.join(at, k) for k in ('writer', 'log', 'compatible', 'i2c', 'seen', 'ran')}
    with open(path['compatible'], 'wb') as f:
        f.write(b'xiegu,x6200\0allwinner,sun8i-r16\0')
    open(path['i2c'], 'wb').close()
    for k, text in (('seen', 'kept'), ('ran', ran)):
        if os.path.exists(path[k]):
            os.remove(path[k])
        if text:
            with open(path[k], 'w') as f:
                f.write(text + ' 1\n' if k == 'seen' else text + '\n')
    m, s = pty.openpty()
    tty.setraw(s)
    define = {'UART': os.ttyname(s), 'I2C_BUS': path['i2c'], 'DT_COMPAT': path['compatible'],
              'BASE_SEEN': path['seen'], 'BASE_RAN': path['ran']}
    if says is not None:
        define['SIM_BASE_VERSION'] = says
    subprocess.run([cc, '-O1', '-w', '-I', stub, '-I', HERE, '-DBACK_WAIT_S=1', '-o', path['writer'], src] +
                   ['-D%s="%s"' % d for d in define.items()], check=True)
    sends = volts and [packets.packet(packets.X6200_OLD if says == '1.0.6' else packets.X6200, v) for v in volts]
    with open(path['log'], 'w') as log:
        p = subprocess.Popen([path['writer'], '--flash', files[ver], '--yes', '--recover', '--unknown-ok', '--held-by',
                              str(os.getpid())], stdout=log, stderr=subprocess.STDOUT)
        t0 = time.time()
        asked, got = base(m, lambda: p.poll() is not None or time.time() - t0 > 90, sends)
        if p.poll() is None:
            p.kill()
        rc = p.wait()
    asked += read(m, 4096, 0.1)
    log = open(path['log']).read()
    seen = open(path['seen']).read() if os.path.exists(path['seen']) else ''
    if reason:
        good = rc == 1 and reason in log and not asked and not got and seen == 'kept 1\n'
    else:
        want = open(files[ver], 'rb').read()
        good = rc == 0 and got == want + b'\xff' * (-len(want) % 1024) and seen != 'kept 1\n' and \
            not os.path.exists(path['ran'])
    return good, '%-34s %s: exit %d, %d bytes asked, %d written (%s)' % (
        name, 'refused' if reason else 'written', rc, len(asked), len(got), path['log'])


def flash_sh(work, built, writer, goes_on):
    """flash.sh with this writer in build/base_update: it goes on to the radio (here an ssh and an scp of the test's own,
    which only say that they were called), or stops before it when the writer does not have the rules as they are now"""
    top = os.path.join(work, built)
    for d in ('tools', 'bin', 'build/base_update'):
        os.makedirs(os.path.join(top, d), exist_ok=True)
    for link, to in (('tools/base_update', HERE), ('rootfs', os.path.join(HERE, '../../rootfs'))):
        if not os.path.islink(os.path.join(top, link)):
            os.symlink(to, os.path.join(top, link))
    called = os.path.join(top, 'called')
    for name, text in (('bin/ssh', '#!/bin/sh\necho "$0" >> %s\nexit 1\n' % called),
                       ('bin/scp', '#!/bin/sh\necho "$0" >> %s\nexit 1\n' % called),
                       ('build/base_update/base_flash', writer), ('mine.xgf', 'a file')):
        with open(os.path.join(top, name), 'wb') as f:
            f.write(text if isinstance(text, bytes) else text.encode())
        os.chmod(os.path.join(top, name), 0o755)
    if os.path.exists(called):
        os.remove(called)
    r = subprocess.run(['bash', os.path.join(top, 'tools/base_update/flash.sh'), 'root@radio.invalid', '--flash', '--yes',
                        '--file', os.path.join(top, 'mine.xgf')], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, env=dict(os.environ, HOME=top, PATH=os.path.join(top, 'bin') + ':' +
                                                          os.environ['PATH']))
    good = r.returncode != 0 and os.path.exists(called) == goes_on and (b'was built before' in r.stdout) != goes_on
    return good, 'flash.sh with a writer built %s the rules %s' % (
        built, 'goes on to the radio' if goes_on else 'stops before it asks for the radio')


def main():
    cc, stub, work = sys.argv[1:4]
    work = os.path.join(os.path.abspath(work), 'gate')
    os.makedirs(work, exist_ok=True)
    src, files = standins(work)
    # a process for each: a writer refuses a port that anybody but the one who lent it has open
    with multiprocessing.Pool(len(SCENARIOS)) as pool:
        results = pool.starmap(run, [(n, cc, stub, work, src, files) for n in SCENARIOS], chunksize=1)
    results.append(flash_sh(work, 'with', open(os.path.join(work, '00', 'writer'), 'rb').read(), True))
    results.append(flash_sh(work, 'before', b'a writer of before', False))
    results.append(flash_sh(work, 'with an X6100 under', b'every write by the rules of base_gate.h: Xiegu\'s 1.0.8 '
                            b'first, and none under 13.0 V at the DC input\n', False))
    for good, line in results:
        print('%s  %s' % ('PASS' if good else 'FAIL', line))
    return 0 if all(good for good, _ in results) else 1


if __name__ == '__main__':
    sys.exit(main())
