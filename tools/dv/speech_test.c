// SPDX-License-Identifier: GPL-3.0-or-later
// Exercise the real speech library in memory, without the network helper.
#include "speech.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    for (dv_mode_t mode = DV_DSTAR; mode < DV_COUNT; mode++) {
        speech_t speech;
        assert(speech_open(&speech, mode));
        dv_link_t l = {.ready = true, .id = 7, .other = 7, .peer.mode = mode};
        dv_press(&l, 100);
        int frames = 0, peak = 0;
        for (int i = 0; i < 50; i++) {
            int16_t pcm[320];
            for (int j = 0; j < 320; j++) pcm[j] = 9000 * sin((i * 320 + j) * 0.083);
            dv_audio_t encoded, decoded;
            assert(speech_encode(&speech, pcm, &encoded));
            dv_packet_t b = dv_voice(&l, &encoded), reply;
            if (!b.n) continue;
            assert(dv_receive(&l, b.data, b.n, &reply, &decoded) == DV_AUDIO);
            for (int row = 0; row < (mode == DV_FUSION ? 5 : 1); row++) {
                assert(speech_decode(&speech, &decoded, row, pcm));
                frames++;
                for (int j = 0; j < 320; j++)
                    if (abs(pcm[j]) > peak) peak = abs(pcm[j]);
            }
        }
        assert(frames == 50 && peak > 100);
        speech_free(&speech);
    }
    puts("PASS: PCM to codec to network frames and back, 50 frames per mode");
}
