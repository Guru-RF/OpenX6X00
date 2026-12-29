// digital_modes.cpp
// Implementation of the C API for digital mode (FT8/FT4) preset navigation.
//
// This is the C++/C API boundary: it reads the current front-panel frequency
// from the global SettingsManager (cfg_sm), queries the preset through
// DigitalModesTable (db.h/db.cpp) and writes the found frequency/mode back
// through the computed params cp_fg_freq / cp_cur_mode (their reverse paths
// write into the active VFO band params and trigger mode/band switching).

#include "digital_modes.h"

#include <atomic>
#include <cstdio>
#include <string>

#include "../qo100.h"
#include "db.h"
#include "settings_manager.h"

namespace {

// Label of the last successfully loaded preset; retained only until the next
// successful load (matches the legacy C module's strdup'ed label).
std::string last_label;

// Its frequency, read by the web remote's thread
std::atomic<int32_t> last_freq{0};

} // namespace

// Applies a found preset: its frequency and mode, its label for cfg_digital_label_get
static bool apply(const DigitalModesTable::LoadResult &result) {
    if (result.rc != SUCCESS) {
        return false;
    }

    last_label = result.value.label;
    last_freq  = result.value.freq;
    cfg_sm.cp_fg_freq.set(result.value.freq);
    cfg_sm.cp_cur_mode.set(result.value.mode);
    return true;
}

extern "C" bool cfg_digital_load(int8_t dir, cfg_digital_type_t type) {
    int32_t       cur_freq = cfg_sm.cp_fg_freq.get();
    const qo100_t sat      = {cfg_sm.p_qo100.get() != 0, cfg_sm.p_qo100_rx_if.get(), cfg_sm.p_qo100_tx_if.get()};

    if (dir == 0) {
        auto closest = DigitalModesTable::find_closest(type, cur_freq);

        // On QO-100 (#394) the dial stays where the operator has it, in the preset's mode
        if (closest.rc == SUCCESS && qo100_here(&sat, cur_freq)) {
            closest.value.label = QO100_NAME;
            closest.value.freq  = cur_freq;
        }
        return apply(closest);
    }

    auto step = dir > 0 ? DigitalModesTable::find_next : DigitalModesTable::find_prev;
    auto next = step(type, cur_freq);

    // Past the presets where QO-100's converter comes in (6 m's, for 50.500 MHz): the dial is on the satellite there
    while (next.rc == SUCCESS && qo100_here(&sat, next.value.freq)) {
        next = step(type, next.value.freq);
    }
    return apply(next);
}

extern "C" bool cfg_digital_load_at(int32_t freq, cfg_digital_type_t type) {
    return apply(DigitalModesTable::find_closest(type, freq));
}

extern "C" const char *cfg_digital_label_get(void) {
    return last_label.c_str();
}

extern "C" int32_t cfg_digital_freq_get(void) {
    return last_freq;
}

extern "C" int cfg_digital_list(cfg_digital_type_t type, cfg_digital_preset_t *out, int max) {
    int n = 0;

    for (int32_t f = 0; n < max; n++) {
        auto r = DigitalModesTable::find_next(type, f);
        if (r.rc != SUCCESS) {
            break;
        }
        f           = r.value.freq;
        out[n].freq = f;
        snprintf(out[n].label, sizeof(out[n].label), "%s", r.value.label.c_str());
    }
    return n;
}
