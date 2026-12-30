#include "settings_manager_api.h"

#include "cursor_tune.h"
#include "db.h"
#include "ham_bands.h"
#include "freq_steps.h"
#include "settings_manager.h"
#include "../band_plan.h"
#include "../tx_player.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <iterator>
#include <string_view>

// SettingsManager-level operations exposed to C. cfg_api_init lives in
// cfg_api.cpp (it also fills the extern parameter pointers); these are the
// pure manager operations that mostly touch only cfg_sm.

int32_t cfg_transverter_shift_for(int32_t freq) {
    return cfg_sm.transverter_shift_for(freq);
}

band_use_t cfg_band_use(int32_t start, int32_t stop) {
    return cfg_sm.band_use(start, stop);
}

bool cfg_is_valid_hw_freq(int32_t freq) {
    return cfg_sm.is_valid_hw_freq(freq);
}

bool cfg_is_rx_only_freq(int32_t freq) {
    return cfg_sm.is_rx_only_freq(freq);
}

bool cfg_is_tx_freq(int32_t freq) {
    return cfg_sm.is_tx_freq(freq);
}

bool cfg_wr12_freq(int32_t freq) {
    return cfg_sm.wr12_freq(freq);
}

static std::atomic<const char *(*)(void)> tx_block{nullptr};

void cfg_tx_block_set(const char *(*block)(void)) {
    tx_block.store(block);
}

const char *cfg_tx_block(void) {
    const char *(*block)(void) = tx_block.load();

    return block ? block() : nullptr;
}

const char *cfg_tx_refusal(int32_t freq) {
    const char *block = cfg_tx_block();

    if (block) {
        return block;
    }
    return tx_ranges_why(cfg_tx_check(freq));
}

ham_tx_t cfg_tx_check(int32_t freq) {
    return tx_ranges_check(static_cast<tx_ranges_t>(cfg_sm.p_tx_ranges.get()), freq, cfg_sm.is_tx_freq(freq),
                           cfg_sm.transverter_shift_for(freq), cfg_sm.p_tx_outside_bands.get());
}

bool cfg_tx_ranges_narrow(void) {
    return cfg_sm.p_tx_ranges.get() != TX_RANGES_BANDS;
}

const char *cfg_tx_ranges_path(void) {
    return BOARD_DATA "/tx_ranges.conf";
}

tx_ranges_own_t cfg_tx_ranges_load(void) {
    tx_ranges_own_t st = tx_ranges_own_load(cfg_tx_ranges_path());

    /* The log says what the list was at each read: what a radio transmitted on is then known afterwards. A radio
     * without the file and on another choice says nothing */
    if (st.missing && cfg_sm.p_tx_ranges.get() != TX_RANGES_OWN) {
        return st;
    }
    if (st.missing) {
        fprintf(stderr, "TX ranges: no %s: the own list is empty, no TX anywhere\n", cfg_tx_ranges_path());
        return st;
    }
    fprintf(stderr, "TX ranges: own list from %s: %d range(s)", cfg_tx_ranges_path(), st.count);
    for (int i = 0; i < st.count; i++) {
        int32_t lo, hi;

        if (tx_ranges_own_get(i, &lo, &hi)) {
            fprintf(stderr, "%s%d-%d", i ? ", " : ": ", (int)lo, (int)hi);
        }
    }
    if (st.bad) {
        fprintf(stderr, "; %d line(s) not read, the first line %d", st.bad, st.first_bad);
    }
    fprintf(stderr, "%s\n", st.count ? "" : ": no TX anywhere with Own list");
    return st;
}

void cfg_tx_ranges_changed(void) {
    cfg_sm.s_tx_ranges_read.set(cfg_sm.s_tx_ranges_read.get() + 1);
}

/* tools/tune/tune_test.c keeps a copy of this one and cfg_tx_refusal_text: change both */
const char *cfg_tx_mhz(int32_t freq, char *buf, size_t size) {
    int32_t f      = freq < 0 ? -freq : freq;   /* a TX shift below 0 Hz */
    int32_t sub    = f % 1000000;
    int     digits = 3;

    if (sub % 1000) {
        for (digits = 6; sub % 10 == 0; digits--) sub /= 10;
    } else {
        sub /= 1000;
    }
    snprintf(buf, size, "%s%d.%0*d MHz", freq < 0 ? "-" : "", (int)(f / 1000000), digits, (int)sub);
    return buf;
}

const char *cfg_tx_refusal_text(int32_t freq, char *buf, size_t size) {
    const char *why = cfg_tx_refusal(freq);
    char        mhz[24];

    if (!why) {
        return NULL;
    }
    if (freq == 0) {    /* radio_tx_freq off the transponder, or no TX on the IF set (#394) */
        snprintf(buf, size, "QO-100: no uplink there");
        return buf;
    }
    snprintf(buf, size, "%s: %s", cfg_tx_mhz(freq, mhz, sizeof(mhz)), why);
    return buf;
}

bool cfg_tx_range(int32_t freq, int32_t *lo, int32_t *hi) {
    struct Range {
        bool    on;
        int32_t from, to, shift;
    };
    const Range r[] = {
        {cfg_sm.p_transverter_0_shift.get() != 0, cfg_sm.p_transverter_0_from.get(), cfg_sm.p_transverter_0_to.get(),
         cfg_sm.p_transverter_0_shift.get()},
        {cfg_sm.p_transverter_1_shift.get() != 0, cfg_sm.p_transverter_1_from.get(), cfg_sm.p_transverter_1_to.get(),
         cfg_sm.p_transverter_1_shift.get()},
        {true, SettingsManager::HF_MIN_FREQ, SettingsManager::HF_MAX_FREQ, 0},
    };

    for (size_t k = 0; k < std::size(r); k++) {
        if (!r[k].on || freq < r[k].from || freq > r[k].to) {
            continue;
        }
        *lo = r[k].from;
        *hi = r[k].to;
        if (k == std::size(r) - 1 && !cfg_sm.p_tx_outside_bands.get() && !ham_band_of(freq, lo, hi)) {
            return false;   /* HF outside the amateur bands (#121) */
        }
        for (size_t j = 0; j < k; j++) {    /* one before it covers part of it: there the radio goes another way */
            if (!r[j].on) {
                continue;
            }
            if (r[j].from > freq) {
                *hi = std::min(*hi, r[j].from - 1);
            }
            if (r[j].to < freq) {
                *lo = std::max(*lo, r[j].to + 1);
            }
        }
        /* South Korea's ranges or the own list (#247), where the radio's own output goes: the SWR scan sweeps no
         * further. False where cfg_tx_refusal refuses */
        return tx_ranges_narrow(static_cast<tx_ranges_t>(cfg_sm.p_tx_ranges.get()), freq, r[k].shift, lo, hi);
    }
    return false;
}

bool cfg_tx_scan_range(int32_t freq, int32_t *lo, int32_t *hi) {
    if (!cfg_tx_range(freq, lo, hi)) {
        return false;
    }
    if (cfg_sm.p_tx_outside_bands.get()) {
        return true;    /* TX outside the bands on: the user's choice, as before */
    }

    std::vector<int32_t> start, stop;

    for (const BandInfo &b : BandsTable::all_bands()) {
        if (b.type == BAND_ACTIVE) {
            start.push_back(static_cast<int32_t>(b.start_freq));
            stop.push_back(static_cast<int32_t>(b.stop_freq));
        }
    }
    ham_band_scan_range(freq, start.data(), stop.data(), static_cast<int>(start.size()), lo, hi);
    return true;
}

bool cfg_band_usable(void) {
    BandInfoLoadResult b = BandsTable::get_by_id(cfg_sm.current_band_id());
    return b.rc != SUCCESS || cfg_sm.band_use(b.value.start_freq, b.value.stop_freq) != BAND_USE_NONE;
}

void cfg_api_flush_all(void) {
    cfg_sm.flush_all();
}

void cfg_api_start_flush_thread(void) {
    cfg_sm.start_flush_thread();
}

void cfg_api_stop_flush_thread(void) {
    cfg_sm.stop_flush_thread();
}

// Initial dial positions, in Hz. Prefer Region 1 QRP activity centres.
// The 160 m phone and 60 m positions are listening defaults. The 80 m
// alternate is clear of the Region 2 emergency centre at 3.985 MHz.
// Alternate listening positions keep a stop when the plan has less CW
// spectrum (Region 3) or phone starts higher. No phone stop on 30 m.
static constexpr struct {
    int32_t cw, phone, cw_alt, phone_alt;
} key_starts[] = {
    { 1'836'000,  1'910'000, 1'825'000,         0},
    { 3'560'000,  3'690'000, 3'530'000, 3'860'000},
    { 5'353'000,  5'360'000,         0,         0},
    { 7'030'000,  7'090'000, 7'025'000, 7'285'000},
    {10'116'000,          0,         0,         0},
    {14'060'000, 14'285'000,         0,         0},
    {18'086'000, 18'130'000,         0,         0},
    {21'060'000, 21'285'000,         0,         0},
    {24'906'000, 24'950'000,         0,         0},
    {28'060'000, 28'360'000,         0,         0},
    {50'090'000, 50'150'000,         0,         0},
};

// CW transmits on the dial. Leave a key tone on each side of the carrier.
// For SSB leave room for the transmit filter on the occupied side only.
// A base without an adjustable filter gets at least 3 kHz of clearance.
static int32_t dial_margin(SettingsManager &s, bool cw) {
    if (cw) return s.p_key_tone.get();
    const int32_t high = s.p_tx_filter_high.get();
    if (high < 2000 || high > 4000) return 4000;
    return (s.hw_caps_ & HW_CAP_TX_FILTER) ? high : std::max(3000, high);
}

struct DialSpan {
    int32_t lo, hi;
};

static DialSpan usable_span(int32_t first, int32_t last, int32_t mode, int32_t margin) {
    return {mode == radio_mode_usb ? first : first + margin,
            mode == radio_mode_lsb ? last : last - margin};
}

// Round towards the interior. A narrow interval between grid points
// still gets a stop at its first usable Hz.
static int32_t inward_step(int32_t lo, int32_t hi, int32_t step, bool up) {
    if (!up) return std::max(lo, hi - hi % step);
    const int64_t grid = ((int64_t(lo) + step - 1) / step) * step;
    return grid <= hi ? static_cast<int32_t>(grid) : lo;
}

// The radio and the browser pass the live plan. No plan means hardware
// recovery, e.g. when the WR12 is disconnected, never a filtered key step.
bool SettingsManager::band_step(bool up, int (*plan_type)(int32_t)) {
    const int32_t here = cp_fg_freq.get(), mode = cp_cur_mode.get();
    const bool enabled = plan_type && p_band_key_mode.get();
    const bool cw = enabled && (mode == radio_mode_cw || mode == radio_mode_cwr);
    const bool ssb = enabled && (mode == radio_mode_lsb || mode == radio_mode_usb);
    const bool on_a = p_band_current_vfo.get() == RADIO_VFO_A;
    const char *memory = cw ? (on_a ? "key_a_cw" : "key_b_cw")
                       : ssb ? (on_a ? "key_a_ssb" : "key_b_ssb") : nullptr;
    const std::string group = plan_type ? p_band_key_group.get() : "";
    BandParamsTable::KeyRows rows;
    if ((memory || !group.empty()) && !BandParamsTable::key_rows(rows, memory)) return false;

    // A saved dial is useful only if the band still owns it, the hardware
    // can tune it, and the live plan still marks it for this mode. The strip
    // can also contain user-defined bands, e.g. CB, outside the amateur plan.
    auto matches = [&](int32_t hz, int32_t id) {
        if (hz <= 0 || !is_valid_hw_freq(hz) || !ham_band_of(hz, nullptr, nullptr) ||
            plan_type(hz) != (cw ? BP_CW : BP_ALL)) return false;
        const auto band = BandsTable::get_by_freq(static_cast<uint32_t>(hz));
        return band.rc == SUCCESS && band.value.type == BAND_ACTIVE && band.value.id == id;
    };

    // One pass in dial order, with the original active, direction and hardware
    // tests. An empty selection or the end of the list leaves the dial alone.
    const auto all = BandsTable::all_bands();
    const int32_t margin = memory ? dial_margin(*this, cw) : 0;
    bool group_available = group.empty();
    for (size_t k = 0; k < all.size(); ++k) {
        const auto &b = all[up ? k : all.size() - 1 - k];
        const auto lo = static_cast<int32_t>(b.start_freq), hi = static_cast<int32_t>(b.stop_freq);
        if (b.type != BAND_ACTIVE || band_use(lo, hi) == BAND_USE_NONE) continue;

        const auto it = rows.find(b.id);
        const BandParamsTable::KeyRow empty;
        const auto &row = it == rows.end() ? empty : it->second;
        if (!row.in_group(group)) continue;
        // A group with only the current band is valid. An obsolete name
        // should be reported without silently widening the selection.
        group_available = true;
        if (b.id == band_id_ || (up ? lo < here : hi > here)) continue;
        if (!memory) {
            p_band_id.set(b.id);
            return true;
        }

        // A plain split is a saved pair. Overriding one dial would leave
        // the other on an unrelated frequency and possibly another mode.
        if (row.split && !row.shift) continue;
        auto fits = [&](int32_t hz) {
            if (hz < lo || hz > hi || !matches(hz, b.id)) return false;
            const auto target_mode = cw ? mode : default_mode(hz);
            const int type = cw ? BP_CW : BP_ALL;
            if (target_mode != radio_mode_usb && plan_type(hz - margin) != type) return false;
            if (target_mode != radio_mode_lsb && plan_type(hz + margin) != type) return false;
            if (!row.split) return true;
            // TX shift follows the active dial. Even in REV the band belongs
            // to A. Do not take a stop that would move A into another band.
            const int64_t shift = row.shift;
            const int64_t other = hz + (on_a ? shift : -shift);
            if (other <= 0 || other > INT32_MAX || !is_valid_hw_freq(static_cast<int32_t>(other)))
                return false;
            return on_a || (other >= lo && other <= hi && cfg_band_of(static_cast<int32_t>(other)) == b.id);
        };
        int32_t target = fits(row.hz) ? row.hz : 0;
        if (!target) {
            for (const auto &dial : key_starts) {
                const int32_t hz = cw ? dial.cw : dial.phone;
                const int32_t alt = cw ? dial.cw_alt : dial.phone_alt;
                if (fits(hz)) target = hz;
                else if (fits(alt)) target = alt;
                if (target) break;
            }
        }
        if (!target) continue;

        // Capture only a successful key departure. A tune across an edge, a
        // memory recall or an app's temporary frequency must not write here.
        if (band_id_ != BAND_UNDEFINED && matches(here, band_id_))
            pending_writes_.write(StorageKey{StorageType::BAND, band_id_, memory}, here);
        switch_band(b.id, false, target, cw ? mode : default_mode(target));
        return true;
    }
    return group_available;
}

// A detent inside the current interval is just a tune. At a gap take the first
// eligible interval in dial order, regardless of the accelerated event's size.
// The knob never reads or writes the separate BAND key dial memories.
bool SettingsManager::dial_step(int32_t here, int32_t proposed, int32_t step, bool allow_jump, cfg_dial_span_fn span) {
    if (!p_dial_follow_mode.get() || p_band_split.get()) return false;
    const int32_t mode = cp_cur_mode.get();
    const bool cw = mode == radio_mode_cw || mode == radio_mode_cwr;
    if (!cw && mode != radio_mode_lsb && mode != radio_mode_usb) return false;
    if (!span || step <= 0 || here != cp_fg_freq.get() || proposed == here) return true;

    const bool up = proposed > here;
    const int type = cw ? BP_CW : BP_ALL;
    int32_t first, last;
    bool covered = false;
    const bool found = span(here, type, up, &first, &last, &covered);
    // Outside the built-in plan (e.g. CB, a transverter or WR12), use
    // ordinary tuning in both directions. A display-only row is not a plan.
    if (!covered) return false;
    if (!found) return true;
    const int32_t margin = dial_margin(*this, cw);

    // The normal path avoids loading the band list, saved settings or group
    // memberships on every encoder event. The VFO observer reuses the lookup.
    const auto current = usable_span(first, last, mode, margin);
    if (here >= first && here <= last && current.lo <= current.hi) {
        // A direct dial entry may already lie in the margin. A turn back
        // into the segment must re-enter it rather than skip a whole band.
        if ((up && proposed < current.lo) || (!up && proposed > current.hi))
            proposed = inward_step(current.lo, current.hi, step, up);
    }
    if (here >= first && here <= last && proposed >= current.lo && proposed <= current.hi &&
        band_id_ != BAND_UNDEFINED && is_valid_hw_freq(proposed)) {
        const auto dest = BandsTable::get_by_freq(static_cast<uint32_t>(proposed));
        if (dest.rc == SUCCESS && dest.value.type == BAND_ACTIVE && dest.value.id == band_id_) {
            cp_fg_freq.set(proposed);
            return true;
        }
    }
    if (!allow_jump) return true;

    BandParamsTable::KeyRows rows;
    if (!BandParamsTable::key_rows(rows)) return true;
    const auto all = BandsTable::all_bands();
    const auto group = p_band_key_group.get();
    for (;;) {
        int32_t best = 0, id = BAND_UNDEFINED;
        for (const auto &b : all) {
            if (b.type != BAND_ACTIVE || b.start_freq > INT32_MAX || b.stop_freq > INT32_MAX) continue;
            // Pad the plan segment, not a row boundary inside it. Changing
            // bands selects the usual sideband, staying on one preserves it.
            const auto dst_mode = cw || b.id == band_id_ ? mode : default_mode(first);
            const auto limit = usable_span(first, last, dst_mode, margin);
            int32_t lo = std::max(limit.lo, static_cast<int32_t>(b.start_freq));
            int32_t hi = std::min(limit.hi, static_cast<int32_t>(b.stop_freq));
            if (lo > hi || (up ? lo < here : hi > here) || band_use(lo, hi) == BAND_USE_NONE) continue;

            // The group filters new bands. A saved split must not come on
            // just because a tuning detent crossed a band edge.
            const auto it = rows.find(b.id);
            const BandParamsTable::KeyRow empty;
            const auto &row = it == rows.end() ? empty : it->second;
            if (b.id != band_id_ && (row.split || !row.in_group(group))) continue;

            // SQL band edges are inclusive. At a shared Hz the higher ID wins.
            // Resolve ownership before testing direction or rounding to a step.
            if (cfg_band_of(lo) != b.id) ++lo;
            if (cfg_band_of(hi) != b.id) --hi;
            if (lo > hi) continue;
            if (up ? lo <= here : hi >= here) continue;
            // Keep the exact entry frequency at an unguarded lower edge.
            const int32_t hz = up && (lo != limit.lo || lo == first)
                             ? lo : inward_step(lo, hi, step, up);
            if ((best && (up ? hz >= best : hz <= best)) || !is_valid_hw_freq(hz) ||
                !ham_band_of(hz, nullptr, nullptr) || cfg_band_of(hz) != b.id) continue;
            best = hz;
            id = b.id;
        }
        if (best) {
            if (id == band_id_) cp_fg_freq.set(best);
            else switch_band(id, true, best, cw ? mode : default_mode(best));
            return true;
        }
        if (up ? last == INT32_MAX : first <= 0) return true;
        const int32_t next = up ? last + 1 : first - 1;
        if (!span(next, type, up, &first, &last, nullptr) || (up ? first < next : last > next)) return true;
    }
}

bool cfg_main_dial(int32_t here, int32_t proposed, int32_t step, bool allow_jump, cfg_dial_span_fn span) {
    cfg_sm.dial_turn(true);
    const bool done = cfg_sm.dial_step(here, proposed, step, allow_jump, span);
    cfg_sm.dial_turn(false);
    return done;
}

void cfg_dial_set(int32_t freq) {
    cfg_sm.dial_turn(true);
    cfg_sm.cp_fg_freq.set(freq);
    cfg_sm.dial_turn(false);
}

bool cfg_cursor_on(void) {
    return cfg_sm.cursor_on();
}

int32_t cfg_cursor_lo_off(void) {
    const int32_t lo = cfg_sm.cursor_lo();

    return lo - cursor_tune_grid(lo);
}

void cfg_cursor_fit(void) {
    cfg_sm.cursor_fit();
}

void cfg_band_load_next(bool up) {
    cfg_sm.band_step(up, nullptr);
}

bool cfg_band_key(bool up, int (*plan_type)(int32_t)) {
    return cfg_sm.band_step(up, plan_type);
}

float tx_digital_cap(void) {
    return cfg_sm.p_digi_cap.get();
}

void cfg_pwr_set(float watts) {
    cfg_sm.p_pwr.set(watts);
}

void cfg_hw_caps_set(uint32_t caps) {
    cfg_sm.hw_caps_ = caps;
    cfg_sm.cursor_look();
    cfg_sm.cp_mode_lo_offset.recompute();
    cfg_sm.cp_mode_tx_lo_offset.recompute();
    cfg_sm.cp_iambic_mode.recompute();
}

void cfg_carrier_offset_set(int32_t usb, int32_t lsb) {
    cfg_sm.carrier_usb_.store(usb);
    cfg_sm.carrier_lsb_.store(lsb);
    cfg_sm.cp_mode_lo_offset.recompute();
    cfg_sm.cp_mode_tx_lo_offset.recompute();
    cfg_sm.cp_carrier_offset.recompute();
}

int32_t cfg_carrier_offset_for(int32_t mode) {
    return cfg_sm.carrier_offset(mode);
}

void cfg_pwr_max_set(float watts) {
    cfg_sm.pwr_max_.store(watts);
}

float cfg_pwr_max_get(void) {
    return cfg_sm.pwr_top();
}

float cfg_pwr_scale_max(void) {
    return std::max(BOARD_PWR_MAX, cfg_sm.pwr_max_.load());
}

float cfg_transverter_pwr_for(int32_t freq) {
    return cfg_sm.transverter_pwr_for(freq);
}

float cfg_transverter_pwr_cap(int32_t rx, int32_t tx) {
    return cfg_sm.transverter_pwr_cap(rx, tx);
}

pwr_xvtr_t cfg_pwr_xvtr_set(float watts, bool on_xvtr) {
    switch (cfg_sm.pwr_xvtr_set(watts, on_xvtr)) {
        case SettingsManager::XvtrPwr::HELD:     return PWR_XVTR_HELD;
        case SettingsManager::XvtrPwr::RESTORED: return PWR_XVTR_RESTORED;
        default:                                 return PWR_XVTR_SAME;
    }
}

float cfg_pwr_xvtr_get(void) {
    return cfg_sm.pwr_xvtr_.load();
}

void cfg_transverter_name(int32_t freq, char *buf, size_t size) {
    BandInfoLoadResult b     = BandsTable::get_by_freq(static_cast<uint32_t>(freq));
    bool               first = cfg_sm.p_transverter_0_shift.get() && freq >= cfg_sm.p_transverter_0_from.get() &&
                         freq <= cfg_sm.p_transverter_0_to.get();

    if (b.rc == SUCCESS && b.value.id != BAND_UNDEFINED && !b.value.name.empty()) {
        snprintf(buf, size, "%s", b.value.name.c_str());
    } else {
        snprintf(buf, size, "%d", first ? 1 : 2);     /* as Settings numbers them */
    }
}

void cfg_vfo_toggle(void) {
    cfg_sm.vfo_toggle();
}

int32_t cfg_default_mode(int32_t freq) {
    return cfg_sm.default_mode(freq);
}

bool cfg_band_name_at(int32_t freq, char *buf, size_t size) {
    const auto name = BandsTable::name_at(freq);
    if (!size) return false;
    size_t n = std::min(size - 1, name.size());
    while (n && (name[n] & 0xc0) == 0x80) --n;   // keep whole UTF-8 characters
    name.copy(buf, n);
    buf[n] = '\0';
    return n != 0;
}

int cfg_bands_active(int32_t *start, int32_t *stop, char (*names)[16], int max) {
    return cfg_bands_active_ids(NULL, start, stop, names, max);
}

int cfg_bands_active_ids(int32_t *ids, int32_t *start, int32_t *stop, char (*names)[16], int max) {
    std::vector<BandInfo> all = BandsTable::all_bands();
    int                   n   = 0;

    std::sort(all.begin(), all.end(), [](const BandInfo &a, const BandInfo &b) { return a.start_freq < b.start_freq; });
    for (const BandInfo &b : all) {
        if (b.type != BAND_ACTIVE || n >= max || cfg_sm.band_use(b.start_freq, b.stop_freq) == BAND_USE_NONE)
            continue;
        if (ids) ids[n] = b.id;
        start[n] = (int32_t)b.start_freq;
        stop[n]  = (int32_t)b.stop_freq;
        snprintf(names[n], 16, "%s", b.name.c_str());
        n++;
    }
    return n;
}

int cfg_bands_follow_region(int region) {
    int from = cfg_sm.p_band_edges_region.get();

    if (region == from || region < 1 || region > 3) return 0;
    int changed = BandsTable::follow_region(from, region);
    cfg_sm.p_band_edges_region.set(region);
    return changed;
}

int cfg_bands_region(void) {
    return cfg_sm.p_band_edges_region.get();
}

void cfg_band_vfo_copy(void) {
    cfg_sm.cfg_band_vfo_copy();
}

int32_t cfg_mode_change_freq_step(bool up) {
    /* The steps of Settings > Display > Tuning steps (freq_steps.h); int32_t: 100 kHz is past uint16_t. Round at both
     * ends, as FST. A step not in the range (the Panel's API takes any) goes to the one of the range above or below it:
     * it used to go to 100 Hz up and to the top down */
    int32_t step = freq_steps_next(cfg_sm.p_mode_freq_step.get(), up, cfg_sm.p_freq_step_lo.get(),
                                   cfg_sm.p_freq_step_hi.get());

    cfg_sm.p_mode_freq_step.set(step);
    return step;
}

bool cfg_freq_step_at_end(bool up) {
    return freq_steps_at_end(cfg_sm.p_mode_freq_step.get(), up, cfg_sm.p_freq_step_lo.get(),
                             cfg_sm.p_freq_step_hi.get());
}

const char *cfg_freq_step_text(int32_t step, char *buf, size_t size) {
    if (step <= 5000 || step % 1000) {
        snprintf(buf, size, "%d Hz", (int)step);
    } else {
        snprintf(buf, size, "%d kHz", (int)(step / 1000));
    }
    return buf;
}

// --- A band's dial (cfg_band_dial_t) ---

static constexpr const char *band_dial_names[CFG_BAND_DIAL_N] = {
    "vfo", "vfoa_freq", "vfob_freq", "vfoa_mode", "vfob_mode", "vfoa_att", "vfob_att", "vfoa_pre", "vfob_pre",
    "vfoa_agc", "vfob_agc"};
static_assert(std::string_view(band_dial_names[CFG_BAND_DIAL_MODE]) == "vfoa_mode" &&
              std::string_view(band_dial_names[CFG_BAND_DIAL_MODE + 1]) == "vfob_mode");

int32_t cfg_band_current(void) {
    return cfg_sm.current_band_id();
}

int32_t cfg_band_of(int32_t freq) {
    BandInfoLoadResult b = BandsTable::get_by_freq(static_cast<uint32_t>(freq));

    return b.rc == SUCCESS ? b.value.id : BAND_UNDEFINED;
}

bool cfg_band_dial_get(int32_t freq, cfg_band_dial_t *d) {
    int32_t id = cfg_band_of(freq);

    if (id == BAND_UNDEFINED) {
        return false;
    }
    // The band in use too (a band key, CAT or TCI went there while the app was open): its writes still waiting go in
    // first, so the rows read are its dial as it is. Refused, it was taken at a later visit with the app's in it
    cfg_sm.flush_storage(StorageType::BAND, id);
    d->band_id = id;
    for (int i = 0; i < CFG_BAND_DIAL_N; i++) {
        ParamLoadResult<int32_t> r = BandParamsTable::Load<int32_t>(id, band_dial_names[i]);

        if (r.rc != SUCCESS && r.rc != NOT_FOUND) {
            return false;   // not read: the band left alone. Taken as none, its row was deleted on close
        }
        d->stored[i] = r.rc == SUCCESS;
        d->val[i]    = r.value;
    }
    return true;
}

bool cfg_band_dial_put(const cfg_band_dial_t *d) {
    if (d->band_id == BAND_UNDEFINED || d->band_id == cfg_sm.current_band_id()) {
        return false;
    }
    cfg_sm.flush_storage(StorageType::BAND, d->band_id);    // what the app left there, written now and not after this
    cfg_db_tx_lock();       // as the pending writes do: outside the legacy writer's transaction (audit B12)
    for (int i = 0; i < CFG_BAND_DIAL_N; i++) {
        if (d->stored[i]) {
            BandParamsTable::Save<int32_t>(d->band_id, band_dial_names[i], d->val[i]);
        } else {
            BandParamsTable::Remove(d->band_id, band_dial_names[i]);
        }
    }
    cfg_db_tx_unlock();
    return true;
}
