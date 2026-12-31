/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  CW Trainer: the KEY jack belongs to the base. For the GUI's own key, use its edges and
 *  KEY Speed directly, with the same Morse text and gaps as the receiver (#749).
 */

#include "cw_trainer_key.h"
#include "cw_decoder/morse_text.h"

#include <mutex>
#include <vector>

namespace {
std::mutex lock;
bool       listening, down;
uint32_t   edge_ms;
float      dot_ms;   // zero until the first key-down

// MorseText gives strings from the Morse table or literals. Keep them until the GUI's next tick.
std::vector<const char *> pending;
void collect(const char *s, bool) {
    pending.push_back(s);
}
cw::MorseText text(collect);

// Run both at the next key-down (even a whole character can fit between ticks) and in silence.
// A tick read just before a concurrent key-up can be earlier than that edge.
void gap(uint32_t ms) {
    if (down || !dot_ms) return;
    int32_t elapsed = (int32_t)(ms - edge_ms);
    if (elapsed >= 5 * dot_ms) text.put(cw::SYM_WORD_GAP);
    else if (elapsed >= 1.7f * dot_ms) text.put(cw::SYM_CHAR_GAP);
}
} // namespace

void cwt_key_reset(bool listen) {
    std::lock_guard<std::mutex> guard(lock);
    listening = listen;
    down = false;
    dot_ms = 0;
    pending.clear();
    text = cw::MorseText(collect);
}

void cwt_key_edge(bool on, uint32_t ms, int wpm) {
    std::lock_guard<std::mutex> guard(lock);
    if (!listening || on == down) return;
    if (on) {
        gap(ms);
        dot_ms = (float)cw::PARIS_MS / wpm;
    } else {
        text.put(ms - edge_ms >= 2 * dot_ms ? cw::SYM_DAH : cw::SYM_DIT);
    }
    edge_ms = ms;
    down = on;
}

bool cwt_key_used(void) {
    std::lock_guard<std::mutex> guard(lock);
    return dot_ms > 0;
}

void cwt_key_poll(uint32_t ms, void (*give)(const char *)) {
    std::vector<const char *> ready;
    {
        std::lock_guard<std::mutex> guard(lock);
        gap(ms);
        ready.swap(pending);
    }
    for (const char *s : ready) give(s);
}
