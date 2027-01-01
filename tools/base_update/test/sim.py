#!/usr/bin/env python3
"""A simulated X6200 base for base_flash, on this computer: base_flash.c built with its port on a pseudo-terminal and
its I2C bus on an empty file (the I2C commands then fail, as on a base in its bootloader), run as on the radio
(--flash FILE --yes --recover --held-by, as the GUI runs it), against a fake base that streams like the base's
application, answers as Xiegu's bootloader does, or fails in one of the ways Xiegu's app has an answer for. It runs
1.0.8 and has 13.8 V: what a base needs before it takes any file is gate.py's. tools/base_update/test/run.sh runs them
all.

    sim.py CC SRC STUB_DIR WORK_DIR XGF MODE [TAG]

Prints one line, "PASS ..." or "FAIL ...", and exits 0 or 1.

SPDX-License-Identifier: LGPL-2.1-or-later
"""
import binascii
import hashlib
import os
import pty
import select
import shutil
import subprocess
import sys
import threading
import time
import tty

sys.dont_write_bytecode = True
import packets

# mode: (exit status, a line base_flash must log, the bytes received == the file); the file under its own name, but
# in the last four: named as one of OpenX6X00's own releases, which it is only when --list's file says so.
# hang and cut stop a file of 1.2.4-rfg10's size where issue #775's log stops. hang: the base says nothing more, and
# the writer says so. cut: the base's restart takes Linux's power with it, so the writer is gone in the middle of a
# packet, and the line #775's log ends with is the log's last
MODES = {
    'ok':      (0, '1k xmodem send finished.', True),
    'silent':  (0, '[ERR] Wait IAP respond timeout', True),     # Xiegu's app goes on after it: so must base_flash
    'stream':  (0, '[ERR] Clear rx buffer timeout', True),      # likewise
    'dead':    (2, '[ERR] IAP failed, connect timeout', False),
    'noerase': (3, "[ERR] IAP failed, can't erase flash", False),
    'nostart': (3, '1k xmodem timeout.', False),
    'nak':     (3, '1k xmodem bad packet, pn= 100', False),
    'can':     (3, '1k xmodem transfer canceled. (packet 50', False),
    'garbage': (3, '1k xmodem error, = 88 (packet 10', False),
    'eot':     (3, '1k xmodem error, = 0 (after EOT)', True),
    'x6100':   (1, 'refused: nothing was sent to the base', False),  # another radio: nothing at all sent to its base
    'notours': (1, 'refused: nothing was sent to the base', False),  # none of our releases: nor here, --unknown-ok or not
    'newer':   (0, '1k xmodem send finished.', True),           # a release newer than known[], its line in ours.txt
    'hang':    (3, '1k xmodem error, = 0 (packet 449 of 676)', False),
    'cut':     (-9, '1k xmodem send packet: 448 , progress: 66 %, rem: 233472', False),
}
REFUSED = ('x6100', 'notours')
OWN_NAME = ('notours', 'newer', 'hang', 'cut')

cc, src, stub, work, xgf_path, mode = sys.argv[1:7]
tag = sys.argv[7] if len(sys.argv) > 7 else mode
want_rc, want_line, want_data = MODES[mode]
xgf = open(xgf_path, 'rb').read()
extra = []
if mode in OWN_NAME:                               # the same bytes and one more block, under a name of OpenX6X00's own
    xgf += b'OpenX6X00 tests.'
    d = os.path.join(work, 'sim_' + tag + '_dir')
    shutil.rmtree(d, ignore_errors=True)
    os.makedirs(d)
    xgf_path = os.path.join(d, 'x6200_bb_fw_9.9.9-rfg1.xgf')
    with open(xgf_path, 'wb') as f:
        f.write(xgf)
    listp = os.path.join(d, 'ours.txt')
    with open(listp, 'w') as f:                     # as x6x00-base-fetch writes it; for notours another file's sum
        f.write('# test\n9.9.9-rfg1 2030-01-01 x6200_bb_fw_9.9.9-rfg1.xgf %d %s - - -\n' % (
            len(xgf), hashlib.sha256(b'' if mode == 'notours' else xgf).hexdigest()))
    extra = ['--list', listp] + (['--unknown-ok'] if mode == 'notours' else [])
m, s = pty.openpty()
tty.setraw(s)
binp = os.path.join(work, 'sim_' + tag)
logp = os.path.join(work, 'sim_' + tag + '.log')
dtp = os.path.join(work, 'dt_' + tag)              # the device tree's compatible: an X6200's, or another radio's
with open(dtp, 'wb') as f:
    f.write((b'xiegu,x6100' if mode == 'x6100' else b'xiegu,x6200') + b'\0allwinner,sun8i-r16\0')
# The I2C bus: an empty file of this scenario's own, where its ioctls fail as on a base in its bootloader (not
# /dev/null, which every process on Linux holds: the writer would see them all as holders of its bus)
i2cp = os.path.join(work, 'i2c_' + tag)
open(i2cp, 'wb').close()
# The base's version kept for the boot logo (src/base_seen.h), a file of this scenario's own: gone once a write starts,
# the one the base reports after it kept then; let be when nothing was sent. Found from base_flash.c's own folder, as
# src may be a copy elsewhere (run.sh's stand-in)
VERSION = '1.0.8'
seenp = os.path.join(work, 'base_version_' + tag)
with open(seenp, 'w') as f:
    f.write('1.0.7\n')
want_seen = '1.0.7' if mode in REFUSED else VERSION if want_rc == 0 else ''
here = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
subprocess.run([cc, '-O1', '-w', '-I', stub, '-I', here, '-DUART="%s"' % os.ttyname(s), '-DI2C_BUS="%s"' % i2cp,
                '-DBACK_WAIT_S=2', '-DDT_COMPAT="%s"' % dtp, '-DBASE_SEEN="%s"' % seenp,
                '-DBASE_RAN="%s"' % os.path.join(work, 'base_ran_' + tag), '-DSIM_BASE_VERSION="%s"' % VERSION,
                '-o', binp, src], check=True)
log = open(logp, 'w')
# This process holds the port's other end, as the GUI does when it lends the base: --held-by says so (on Linux the
# writer sees every holder in /proc, and would refuse another)
p = subprocess.Popen([binp, '--flash', xgf_path, '--yes', '--recover', '--held-by', str(os.getpid())] + extra,
                     stdout=log, stderr=subprocess.STDOUT)


def rd(n, t):
    b = b''
    end = time.time() + t
    while len(b) < n and time.time() < end:
        r, _, _ = select.select([m], [], [], 0.02)
        if r:
            b += os.read(m, n - len(b))
    return b


def logged(text):
    try:
        return text in open(logp).read()
    except OSError:
        return False


t0 = time.time()
state, asks, got, seq = 'app', 0, bytearray(), 1


def stream():
    """An application that keeps sending and never hands over: blocking writes keep the pseudo-terminal's buffer full,
    so that every one of base_flash's reads finds something, until base_flash has given up waiting"""
    while p.poll() is None and not logged(want_line) and time.time() - t0 < 60:
        os.write(m, b'\x55' * 1024)


if mode not in REFUSED:                         # its packets, until the supply in them is read; then as the mode has it
    packets.until_read(m, [packets.packet(packets.X6200, 138)], lambda: logged('writing the base') or p.poll() is not None)
if mode == 'stream':
    threading.Thread(target=stream, daemon=True).start()
sent = b''
while p.poll() is None:
    if mode in REFUSED:                         # base_flash must not open the port: anything it sends is caught here
        sent += rd(4096, 0.05)                  # (nothing is written to it: no reader, and a full buffer would block)
        continue
    if mode == 'dead':                          # nothing ever: the base gone
        rd(4096, 0.1)
        continue
    if mode in ('silent', 'stream') and not logged(want_line) and time.time() - t0 < 60:
        if mode == 'silent':                    # the 'c's go unanswered until base_flash gave up waiting
            rd(4096, 0.01)
        else:
            time.sleep(0.01)                    # base_flash reads what the stream thread writes
        continue
    if state == 'app' and mode not in ('silent', 'stream'):
        os.write(m, b'\x55' * 64)               # the application's stream until it has been asked twice
        r, _, _ = select.select([m], [], [], 0.003)
        if r and b'c' in os.read(m, 4096):
            asks += 1
            state = 'boot' if asks >= 2 else 'app'
        continue
    state = 'boot' if state == 'app' else state
    b = rd(1, 0.5)
    if not b:
        continue
    if state == 'boot':
        if b == b'c':
            os.write(m, b'y')
        elif b == b'r' and mode != 'noerase':
            time.sleep(1.5)                     # an erase takes a while
            os.write(m, b'g')
        elif b == b'p':
            os.write(m, b'g')
            time.sleep(0.2)
            if mode != 'nostart':
                os.write(m, b'CC')
            state = 'xmodem'
    elif state == 'xmodem':
        if b == b'\x04':
            if mode != 'eot':
                os.write(m, b'\x06')
            continue
        pkt = b + rd(1028, 5)
        if mode == 'hang' and seq > 448:
            continue
        if mode == 'cut' and seq == 500:        # as a power cut: no signal it could catch, nothing flushed after it
            p.kill()
            p.wait()
            break
        ok = len(pkt) == 1029 and pkt[0] == 2 and pkt[1] == seq & 0xff and pkt[2] == (~seq) & 0xff and \
            pkt[1027:] == binascii.crc_hqx(pkt[3:1027], 0).to_bytes(2, 'big')
        if (mode, seq) == ('nak', 100):
            os.write(m, b'\x15')
        elif (mode, seq) == ('can', 50):
            os.write(m, b'\x18')
        elif (mode, seq) == ('garbage', 10):
            os.write(m, b'X')
        else:
            os.write(m, b'\x06' if ok else b'\x15')
            if ok:
                got += pkt[3:1027]
                seq += 1
log.close()
same = bytes(got) == xgf + b'\xff' * (-len(xgf) % 1024)
sent += rd(4096, 0.1) if mode in REFUSED else b''
seen = open(seenp).read().strip() if os.path.exists(seenp) else ''
good = p.returncode == want_rc and logged(want_line) and same == want_data and not (mode in REFUSED and sent) and \
    seen == want_seen
if mode == 'cut':                                  # nothing after that line: what tells it from every other failure
    good = good and open(logp).read().endswith(want_line + '\n')
print('%s %-8s exit %d (want %d), %3d packets, data %s, "%s" %s, version kept: %s, %.0f s' % (
    'PASS' if good else 'FAIL', tag, p.returncode, want_rc, seq - 1, '== file' if same else '!= file',
    want_line, 'logged' if logged(want_line) else 'NOT logged', seen or 'none', time.time() - t0))
sys.exit(0 if good else 1)
