# SPDX-License-Identifier: LGPL-2.1-or-later
"""Mono samples for x6100-sdr. One decoder per connection."""

from array import array
import ctypes as c
import struct


class Opus:
    """UberSDR v1. Decode to 24 kHz mono with the image's libopus, as used by Zello."""
    def __init__(self):
        lib = c.CDLL("libopus.so.0")
        lib.opus_decoder_create.restype = c.c_void_p
        self.decoder = c.c_void_p(lib.opus_decoder_create(24000, 1, None))
        if not self.decoder:
            raise ValueError()
        self.decode = lib.opus_decode
        self.samples = (c.c_short * 2880)()  # at most 120 ms

    def packet(self, data):
        if len(data) <= 13 or data[12] not in (1, 2):
            raise ValueError()
        n = self.decode(self.decoder, data[13:], len(data) - 13, self.samples, len(self.samples), 0)
        if n < 0:
            raise ValueError()
        return bytes(self.samples)[:2*n]


class Ima:
    """IMA/DVI, low nibble first. OpenWebRX inserts a state header every 2002 samples."""
    steps = (7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55,
             60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307,
             337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411,
             1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358,
             5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818,
             18500, 20350, 22385, 24623, 27086, 29794, 32767)

    def __init__(self):
        self.index = self.sample = self.left = 0
        self.buf = bytearray()

    def decode(self, data):
        out = array("h")
        for byte in data:
            for n in (byte & 15, byte >> 4):
                step = self.steps[self.index]
                d = step >> 3
                if n & 1:
                    d += step >> 2
                if n & 2:
                    d += step >> 1
                if n & 4:
                    d += step
                self.sample = min(32767, max(-32768, self.sample + (-d if n & 8 else d)))
                self.index = min(88, max(0, self.index + (-1, -1, -1, -1, 2, 4, 6, 8)[n & 7]))
                out.append(self.sample)
        return out.tobytes()

    def synced(self, data):
        self.buf.extend(data)
        while self.buf:
            if not self.left:
                pos = self.buf.find(b"SYNC")
                if pos < 0:
                    del self.buf[:-3]
                    return
                del self.buf[:pos]
                if len(self.buf) < 8:
                    return
                self.index, self.sample = struct.unpack_from("<hh", self.buf, 4)
                del self.buf[:8]
                if not 0 <= self.index <= 88:
                    continue
                self.left = 1001
            size = min(self.left, len(self.buf))
            yield self.decode(self.buf[:size])
            del self.buf[:size]
            self.left -= size


def alaw(byte):
    a = byte ^ 0x55
    exponent = (a >> 4) & 7
    level = ((a & 15) * 16 + 8 + (256 if exponent else 0)) << max(0, exponent - 1)
    return level if a & 128 else -level


def signed(value, bits=32):
    sign = 1 << (bits - 1)
    return ((value + sign) & (2 * sign - 1)) - sign


class WebAudio:
    """WebSDR tagged blocks. Wire format also served by ka9q_ubersdr (websdr_adpcm.go)."""
    def __init__(self):
        self.rate = 8000
        self.step = self.width = self.direct = 0
        self.reset()

    def reset(self):
        self.taps = [0] * 20
        self.history = [0] * 20
        self.integral = 0

    def residuals(self, data, start):
        # MSB first. A unary quotient, or the escape followed by an 8-bit quotient.
        bit = start * 8 + (4 if data[start] & 128 else 1)

        def take(n):
            nonlocal bit
            pos, offset = divmod(bit, 8)
            bit += n
            if bit > len(data) * 8:
                raise ValueError()
            word = (data[pos] << 8) | (data[pos + 1] if pos + 1 < len(data) else 0)
            return (word >> (16 - offset - n)) & ((1 << n) - 1)

        width = self.width
        if not 1 <= width <= 5:
            raise ValueError()
        shrink = (999, 999, 8, 4, 2, 1)
        for _ in range(128):
            for q in range(15 - width):
                if take(1):
                    break
            else:
                q = take(8)
            lost = (q >= shrink[width]) + (q >= shrink[width - 1])
            magnitude = (q << (width - 1)) + (take(width - 1 - lost) << lost)
            yield -magnitude - (1 << lost) if take(1) else magnitude
        self.next = (bit + 7) // 8

    def reconstruct(self, residual):
        # The predictor and adaptation products wrap at 32 bits. Division rounds toward zero.
        total = signed(sum(a * b for a, b in zip(self.taps, self.history)))
        error = residual * self.step + self.step // 2
        shift = 12 if self.direct else 14
        for i, old in enumerate(self.history):
            tap = self.taps[i]
            self.taps[i] = signed(tap - (tap >> 7) + (signed(old * (error >> 4)) >> shift))
        value = int(total / 4096) + error
        self.history = [value] + self.history[:-1]
        sample = signed(value + (self.integral >> 4), 16)
        self.integral = 0 if self.direct else signed(self.integral + 2 * value)
        return sample

    def blocks(self, data):
        pos = 0
        while pos < len(data):
            tag = data[pos]
            pos += 1
            if tag in (0x81, 0x82):
                value, = struct.unpack_from(">H", data, pos)
                pos += 2
                if tag == 0x81:
                    if not 4000 <= value <= 50000:
                        raise ValueError()
                    self.rate = value
                else:
                    self.step = value
            elif tag == 0x83:
                self.direct = data[pos] & 16
                pos += 1
            elif tag == 0x84:
                self.reset()
                yield self.rate, bytes(256)
            elif tag == 0x80:
                self.reset()
                yield self.rate, array("h", map(alaw, data[pos:pos+128])).tobytes()
                pos += 128
            elif tag >= 0xf0:
                pos += 1   # signal strength
            elif tag in (0x85, 0x87):
                pos += 6
            elif tag == 0x86:
                continue  # playback delay marker, predictor state carries on
            elif tag < 128 or 0x90 <= tag < 0xe0:
                if tag >= 128:
                    self.width = 14 - (tag >> 4)
                pcm = array("h", map(self.reconstruct, self.residuals(data, pos - 1)))
                pos = self.next
                yield self.rate, pcm.tobytes()
            else:
                raise ValueError()
