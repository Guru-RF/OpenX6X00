// SPDX-License-Identifier: LGPL-2.1-or-later
// One owner for both editors. The configurator schedules changes on the GUI
// thread. The waterfall reads a bounded snapshot without parsing or doing I/O.
#include "custom_markers.h"
#include "band_plan.h"
#include "spot_marks.h"
#include "cfg/settings_manager.h"
#include "cJSON.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <glib.h>
#include <string>

extern "C" {
#include "params/db.h"
}

// Yellow, green, orange, pink, blue, white. Indices persist in marker_list_v1.
const uint32_t marker_colours[] = {0xffdf42, 0x58ed91, 0xff983d, 0xff83c5, 0x79baff, 0xffffff};

static custom_marker_list_t current;
static bool loaded, valid;
static const char unreadable[] = "Cannot read saved markers";

static const char *validate(const custom_marker_list_t &list) {
    if (list.count > MARKER_LIMIT) return "Too many markers";
    for (unsigned i = 0; i < list.count; i++) {
        const auto &m = list.rows[i];
        if (m.hz <= 0 || m.region > 3 || m.colour >= MARKER_COLOURS) return "Invalid marker";
        size_t n = strnlen(m.name, sizeof(m.name));
        if (!n || n > MARKER_NAME_BYTES || !g_utf8_validate(m.name, n, nullptr))
            return "Name must fit in 24 UTF-8 bytes";
        if (strchr(" =+-@", m.name[0]) || m.name[n - 1] == ' ')
            return "Trim spaces and avoid = + - @ at start";
        for (const char *p = m.name; *p; p = g_utf8_next_char(p)) {
            gunichar ch = g_utf8_get_char(p);
            if (!g_unichar_isprint(ch) || (ch != ' ' && g_unichar_isspace(ch)))
                return "Use printable names";
        }
        for (unsigned j = 0; j < i; j++) {
            const auto &other = list.rows[j];
            if (m.hz == other.hz && (!m.region || !other.region || m.region == other.region))
                return "Frequency already marked in this region";
        }
    }
    return nullptr;
}

static bool integer(const cJSON *item, int min, int max) {
    return cJSON_IsNumber(item) && item->valuedouble == item->valueint &&
           item->valueint >= min && item->valueint <= max;
}

// Both the database and socket use [[Hz, name, region, colour], ...].
// Reject the whole list on an error, never silently shorten a row or list.
static const char *decode(const cJSON *array, custom_marker_list_t &list) {
    if (!cJSON_IsArray(array)) return "Expected a marker list";
    list.count = 0;
    const cJSON *row;
    cJSON_ArrayForEach(row, array) {
        if (list.count == MARKER_LIMIT) return "Too many markers";
        if (!cJSON_IsArray(row) || cJSON_GetArraySize(row) != 4) return "Invalid marker row";
        const cJSON *hz = cJSON_GetArrayItem(row, 0);
        const char *name = cJSON_GetStringValue(cJSON_GetArrayItem(row, 1));
        const cJSON *region = cJSON_GetArrayItem(row, 2);
        const cJSON *colour = cJSON_GetArrayItem(row, 3);
        if (!integer(hz, 1, INT32_MAX) || !name || strlen(name) > MARKER_NAME_BYTES ||
            !integer(region, 0, 3) || !integer(colour, 0, MARKER_COLOURS - 1))
            return "Invalid marker fields";
        auto &m = list.rows[list.count++];
        m.hz = hz->valueint;
        strcpy(m.name, name);
        m.region = region->valueint;
        m.colour = colour->valueint;
    }
    return validate(list);
}

static bool encode(const custom_marker_list_t &list, std::string &text) {
    text = "[";
    for (unsigned i = 0; i < list.count; i++) {
        const auto &m = list.rows[i];
        cJSON *name = cJSON_CreateString(m.name);
        char *quoted = name ? cJSON_PrintUnformatted(name) : nullptr;
        cJSON_Delete(name);
        if (!quoted) return false;
        if (i) text += ',';
        text += "[" + std::to_string(m.hz) + "," + quoted + "," +
                std::to_string(m.region) + "," + std::to_string(m.colour) + "]";
        cJSON_free(quoted);
    }
    text += ']';
    return true;
}

const custom_marker_list_t *custom_markers_current(void) {
    if (!loaded) {
        std::string raw = cfg_sm.p_marker_list.get();
        cJSON *array = cJSON_ParseWithOpts(raw.c_str(), nullptr, true);
        valid = decode(array, current) == nullptr;
        cJSON_Delete(array);
        loaded = true;
    }
    return valid ? &current : nullptr;
}

const char *custom_markers_save(const custom_marker_list_t *before, const custom_marker_list_t *after) {
    if (!custom_markers_current()) return unreadable;
    if (database_unsaved()) return "Settings storage unavailable";
    if (const char *error = validate(*after)) return error;
    const char *stale = "Markers changed. Reload before saving";
    if (before->count != current.count) return stale;
    for (unsigned i = 0; i < current.count; i++) {
        const auto &a = before->rows[i], &b = current.rows[i];
        if (a.hz != b.hz || a.region != b.region || a.colour != b.colour || strcmp(a.name, b.name))
            return stale;
    }
    std::string text;
    if (!encode(*after, text)) return "Cannot encode markers";
    cfg_sm.p_marker_list.set(text);
    current = *after;
    return nullptr;
}

const char *MarkerSelection::open(int32_t hz, int region, bool shortcut) {
    const auto *list = custom_markers_current();
    if (!list) return unreadable;
    if (hz <= 0 || region < 1 || region > 3) return "Check dial and region";

    before = *list;
    active_region = region;
    selected = 0;
    for (unsigned i = 0; i < before.count; i++) {
        const auto &row = before.rows[i];
        if (row.hz == hz && (!row.region || row.region == region)) {
            selected = i + 1;
            draft = row;
            return nullptr;
        }
    }

    draft = {};
    draft.hz = hz;
    draft.region = region;
    if (shortcut && before.count == MARKER_LIMIT) return "Marker list full";
    return nullptr;
}

int32_t MarkerSelection::field_hz(const char *text, int32_t detents, int32_t step_hz) {
    if (!text || *text < '0' || *text > '9' || step_hz <= 0) return 0;
    char *end;
    int64_t hz = std::strtoll(text, &end, 10);
    if (*end || hz < 1 || hz > INT32_MAX) return 0;

    // One event may contain many detents. Preserve any offset typed by hand.
    hz += (int64_t)detents * step_hz;
    if (hz < 1) return 1;
    return hz > INT32_MAX ? INT32_MAX : (int32_t)hz;
}

// Keep the frequency captured on the hold. A web edit or a change of region
// while the keyboard was open must not silently change the target.
const char *MarkerSelection::save_name(const char *name, int region) {
    if (selected) return "Marker already exists";
    if (!name || !*name || strlen(name) > MARKER_NAME_BYTES) return "Use 1 to 24 UTF-8 bytes";
    strcpy(draft.name, name);
    return commit(region, false);
}

const char *MarkerSelection::commit(int region, bool remove) {
    if (active_region != region) return "Region changed. Close and try again";
    if (selected > before.count || (remove && !selected)) return "Select a saved marker";
    custom_marker_list_t next = before;
    unsigned index = selected;
    if (remove) {
        for (unsigned i = index; i < next.count; ++i) next.rows[i - 1] = next.rows[i];
        --next.count;
        index = 0;
    } else {
        if (!index && next.count >= MARKER_LIMIT) return "Marker list full";
        if (!index) index = ++next.count;
        next.rows[index - 1] = draft;
    }
    if (const char *error = custom_markers_save(&before, &next)) return error;
    before = next;
    selected = index;
    return nullptr;
}

// A separate reply keeps references out of the editable list, even if the
// personal setting is unreadable. Resolve Auto and the US window on the GUI
// thread, using the waterfall's own filter regardless of overlay visibility.
static const char *calling_marks_reply(marker_request_t &job) {
    const int plan = band_plan_now();
    if (plan < BP_PLAN_R1 || plan >= BP_PLAN_COUNT) return "Band plan unavailable";
    cJSON *root = cJSON_CreateObject();
    if (!root) return "No memory";
    cJSON *rows = cJSON_AddArrayToObject(root, "rows");
    bool ok = rows && cJSON_AddStringToObject(root, "t", "calling_marks") &&
              cJSON_AddStringToObject(root, "plan", band_plan_name(plan)) &&
              cJSON_AddNumberToObject(root, "region", band_plan_region()) &&
              cJSON_AddBoolToObject(root, "enabled", cfg_sm.p_call_marks.get()) &&
              cJSON_AddBoolToObject(root, "custom_enabled", cfg_sm.p_custom_marks.get());
    unsigned cursor = 0;
    while (ok) {
        int32_t hz;
        const char *label = spot_marks_next_calling(plan, &cursor, &hz);
        if (!label) break;
        cJSON *row = cJSON_CreateObject();
        ok = row && cJSON_AddItemToArray(rows, row) &&
             cJSON_AddNumberToObject(row, "hz", hz) && cJSON_AddStringToObject(row, "label", label);
    }
    const char *error = nullptr;
    if (!ok) error = "No memory";
    else if (job.size < 2 || !cJSON_PrintPreallocated(root, job.out, job.size - 1, false))
        error = "Calling marks reply too large";
    else strcat(job.out, "\n");
    cJSON_Delete(root);
    return error;
}

void custom_markers_request(void *arg) {
    auto &job = *static_cast<marker_request_t *>(arg);
    const auto *req = job.request;
    const char *cmd = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(req, "cmd"));
    if (cmd && !strcmp(cmd, "calling_marks_get")) {
        job.error = calling_marks_reply(job);
        return;
    }
    if (!custom_markers_current()) {
        job.error = unreadable;
        return;
    }
    if (!cmd || (strcmp(cmd, "markers_get") && strcmp(cmd, "markers_set"))) {
        job.error = "Unknown marker request";
        return;
    }
    const int region = band_plan_region();
    if (!strcmp(cmd, "markers_set")) {
        // The web editor replaces only this region's rows. Check again here
        // in case Auto or a local setting changed after its last read.
        const cJSON *expected = cJSON_GetObjectItemCaseSensitive(req, "region");
        if (!integer(expected, 1, 3) || expected->valueint != region) {
            job.error = "Markers changed region. Reload before saving";
            return;
        }
        custom_marker_list_t before{}, after{};
        job.error = decode(cJSON_GetObjectItemCaseSensitive(req, "before"), before);
        if (!job.error) job.error = decode(cJSON_GetObjectItemCaseSensitive(req, "rows"), after);
        if (!job.error) job.error = custom_markers_save(&before, &after);
        if (job.error) return;
    }
    std::string text;
    if (!encode(current, text)) {
        job.error = "Cannot encode markers";
        return;
    }
    int n = snprintf(job.out, job.size, "{\"t\":\"markers\",\"region\":%d,\"rows\":%s}\n", region, text.c_str());
    if (n < 0 || (size_t)n >= job.size) job.error = "Marker reply too large";
}
