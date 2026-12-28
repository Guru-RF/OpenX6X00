// SPDX-License-Identifier: LGPL-2.1-or-later
#include "auto_answer.h"

#include <map>
#include <string>
#include <vector>

static constexpr int64_t skip_ns = 30 * 60 * 1000000000LL;
static std::vector<ftx_msg_meta_t> heard;
static std::string pending;
static std::map<std::string, int64_t> failed_until;

void ft8_aa_heard(const ftx_msg_meta_t *cq) {
    heard.push_back(*cq);
}

void ft8_aa_completed(const char *call) {
    if (pending == call) pending.clear();
    /* A late RR73 can still complete a QSO the sequence put aside. */
    failed_until.erase(call);
}

ftx_msg_meta_t ft8_aa_end_slot(FTxQsoProcessor *qso, bool ready, int64_t now_ns, void (*skipped)(const char *call)) {
    ftx_msg_meta_t best = {};
    if (ready) {
        for (auto it = failed_until.begin(); it != failed_until.end();) {
            if (now_ns >= it->second) it = failed_until.erase(it);
            else ++it;
        }
        /* A current QSO that's ready is already over, even if a repeated
         * sign-off didn't log it again. A timeout drops the current QSO.
         * Mark it before ranking CQs heard in the very slot it timed out. */
        if (!pending.empty() && !ftx_qso_processor_has_current(qso)) failed_until[pending] = now_ns + skip_ns;
        for (const auto &cq : heard) {
            if (failed_until.count(cq.call_de)) {
                skipped(cq.call_de);
                continue;
            }
            if ((!best.call_de[0] || cq.local_snr > best.local_snr) && ftx_qso_processor_can_call(qso, cq.call_de))
                best = cq;
        }
        pending = best.call_de;
    }
    heard.clear();
    return best;
}

void ft8_aa_stop(void) {
    heard.clear();
    pending.clear();
}

void ft8_aa_clear(void) {
    ft8_aa_stop();
    failed_until.clear();
}
