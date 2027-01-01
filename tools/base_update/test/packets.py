"""The packets a base's application sends on the port all the time, made here for the simulated bases (sim.py,
sim6100.py, gate.py): base_flash reads the external supply from an X6200's before it writes (src/base_gate.h), and lets
an X6100's be.

SPDX-License-Identifier: LGPL-2.1-or-later
"""
import binascii
import os
import time

# Their bytes, as the GUI's libraries have them (low/flow.h: x6200_flow_t, x6100_flow_t); the X6200's before base 1.0.7
# had 512 floats where the later ones have 512 bytes
X6200, X6200_OLD, X6100 = 552, 2088, 4136
MIRROR = bytes(int('{:08b}'.format(b)[::-1], 2) for b in range(256))


def crc(data):
    """The base's CRC-32: zlib's with the bits the other way round, over the little-endian words from their top byte"""
    words = b''.join(data[i:i + 4][::-1] for i in range(0, len(data), 4))
    return int('{:032b}'.format(binascii.crc32(words.translate(MIRROR)) ^ 0xffffffff)[::-1], 2)


def packet(size, tenths):
    """One packet of size bytes, its external supply at tenths of a volt"""
    p = bytearray((i * 7 + 3) & 0xff for i in range(size))
    p[:4] = b'\xaa\x55\x55\xaa'
    p[size - 28] = tenths
    p[-4:] = crc(p[:-4]).to_bytes(4, 'little')
    return bytes(p)


def slip(p):
    """The same as gdyuldin's base frames it, with an END after it"""
    return p.replace(b'\xdb', b'\xdb\xdd').replace(b'\xc0', b'\xdb\xdc') + b'\xc0'


def put(fd, data):
    """As much of data as the pseudo-terminal takes now, without waiting for its reader: what is left of it"""
    os.set_blocking(fd, False)
    try:
        return data[os.write(fd, data):]
    except BlockingIOError:
        return data
    finally:
        os.set_blocking(fd, True)


def until_read(fd, packets, over):
    """An application that sends its packets, one after another, until over() says that is enough"""
    left, turn = b'', 0
    while not over():
        if not left:
            left = packets[turn % len(packets)]
            turn += 1
        left = put(fd, left)
        time.sleep(0.01)
