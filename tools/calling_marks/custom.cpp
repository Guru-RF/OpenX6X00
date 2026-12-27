// SPDX-License-Identifier: LGPL-2.1-or-later
// Real marker and settings code, with a temporary params.db and no hardware.
#include "cfg/settings_manager.h"
#include "custom_markers.h"
#include "band_plan.h"
#include "spot_marks.h"
#include "calling_marks.h"
#include "cJSON.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

SettingsManager cfg_sm;
static bool unsaved;
extern "C" bool database_unsaved(void) { return unsaved; }
extern "C" bool scheduler_on_gui_thread(void) { return true; }
extern "C" lv_res_t lv_async_call(lv_async_cb_t, void *) { return LV_RES_OK; }
extern "C" lv_res_t lv_async_call_cancel(lv_async_cb_t, void *) { return LV_RES_OK; }

// Exercise the real socket encoding with all Region 1 entries. The renderer
// test checks the actual iterator against all plan and location combinations.
int band_plan_now(void) { return BP_PLAN_R1; }
int band_plan_region(void) { return 1; }
const char *band_plan_name(int plan) { assert(plan == BP_PLAN_R1); return "Region 1"; }
const char *spot_marks_next_calling(int plan, unsigned *cursor, int32_t *hz) {
    assert(plan == BP_PLAN_R1);
    while (*cursor < CALLING_MARK_COUNT) {
        const auto &ref = calling_marks[(*cursor)++];
        if (!(ref.plans & CM_R1)) continue;
        *hz = ref.hz;
        return ref.label;
    }
    return nullptr;
}

static std::string request(const std::string &text, bool ok) {
    assert(text.size() + 1 < 8192);
    cJSON *req = cJSON_Parse(text.c_str());
    assert(req);
    char out[4096] = {};
    marker_request_t job{req, out, sizeof out, nullptr};
    custom_markers_request(&job);
    cJSON_Delete(req);
    assert(ok == !job.error);
    return job.error ? job.error : out;
}

static std::string read_list() {
    return request(R"({"cmd":"markers_get"})", true);
}

static std::string put(const std::string &before, const std::string &after, bool ok) {
    return request("{\"cmd\":\"markers_set\",\"region\":1,\"before\":" + before + ",\"rows\":" + after + "}", ok);
}

static void check_calling() {
    std::string data = request(R"({"cmd":"calling_marks_get"})", true);
    cJSON *reply = cJSON_Parse(data.c_str());
    assert(reply && data.back() == '\n');
    assert(!strcmp(cJSON_GetObjectItem(reply, "plan")->valuestring, "Region 1"));
    assert(cJSON_GetObjectItem(reply, "region")->valueint == 1);
    assert(cJSON_GetArraySize(cJSON_GetObjectItem(reply, "rows")) == 49);
    assert(data.find(R"({"hz":14285000,"label":"14.285 SSB QRP"})") != std::string::npos);
    assert(!!cJSON_IsTrue(cJSON_GetObjectItem(reply, "enabled")) == !!cfg_sm.p_call_marks.get());
    cJSON_Delete(reply);
}

static void shortcut() {
    MarkerSelection m{};
    int dial = cfg_sm.cp_fg_freq.get();
    // The keypad starts from the text, including an off-grid manual entry.
    assert(m.field_hz("21389200") == 21389200);
    assert(m.field_hz("21389200", 1, 100) == 21389300);
    assert(m.field_hz("21389205", -3, 100) == 21388905);
    assert(m.field_hz("21388905", 3, 100) == 21389205);
    assert(m.field_hz("1", INT16_MAX, 100000) == INT32_MAX);
    assert(m.field_hz("2147483647", INT16_MIN, 100000) == 1);
    for (auto bad : {"", "0", "1.5", "-1", "12x", " 12", "2147483648", "9999999999"}) {
        assert(!m.field_hz(bad) && !m.field_hz(bad, 1, 500));
    }
    assert(!m.field_hz("21389200", 1, 0));
    assert(!m.open(14300000, 1, false));
    assert(!m.selected && !m.before.count && m.draft.hz == 14300000);
    auto old = cfg_sm.p_marker_list.get();
    assert(!m.open(14285000, 1, true) && !m.selected && !m.draft.name[0]);
    assert(m.draft.hz == 14285000 && m.draft.region == 1 && m.draft.colour == 0);
    // Cancel by discarding this draft. No setting, even temporarily.
    m = {};
    assert(cfg_sm.p_marker_list.get() == old && !custom_markers_current()->count);
    assert(!m.open(14300000, 1, true));
    for (auto bad : {"", " ", "=Name", "Name ", "1234567890123456789012345", "æææææææææææææ"})
        assert(m.save_name(bad, 1));
    assert(m.save_name("Moved", 2));
    unsaved = true;
    assert(m.save_name("Net", 1) && !custom_markers_current()->count);
    unsaved = false;
    assert(cfg_sm.p_marker_list.get() == old);
    MarkerSelection stale = m;
    assert(!m.save_name("East", 1));
    assert(stale.save_name("Old", 1) && custom_markers_current()->count == 1);
    // A repeat hold offers the saved entry, even with the overlay hidden.
    cfg_sm.p_custom_marks.set(0);
    assert(!m.open(14300000, 1, true) && m.selected == 1 && !strcmp(m.draft.name, "East"));
    assert(m.save_name("Duplicate", 1));
    assert(!m.open(14300000, 2, true) && !m.selected && m.before.count == 1);
    assert(!m.save_name("West", 2));
    assert(!m.open(14300000, 1, true) && m.selected == 1 && m.before.count == 2);
    const auto both = read_list();
    m.draft.hz = m.field_hz("14300000", -40, 1000);
    assert(m.draft.hz == 14260000);
    strcpy(m.draft.name, "SSB");
    assert(read_list() == both);  // Cancel discards this local draft.
    assert(!m.open(14300000, 1, true) && !strcmp(m.draft.name, "East"));
    stale = m;
    m.draft.hz = m.field_hz("14259900", 1, 100);
    strcpy(m.draft.name, "Grænn");
    assert(m.commit(2, false) && m.commit(2, true) && read_list() == both);
    unsaved = true;
    assert(m.commit(1, false) && m.commit(1, true) && read_list() == both);
    unsaved = false;
    assert(!m.commit(1, false));
    assert(stale.commit(1, false) && stale.commit(1, true));
    assert(!m.open(14260000, 1, true) && m.selected == 1 && !strcmp(m.draft.name, "Grænn"));
    assert(m.draft.region == 1 && m.draft.colour == 0 && m.before.count == 2);
    assert(!m.open(14300000, 1, true) && !m.selected && m.commit(1, true));
    assert(!m.open(14260000, 1, true) && !m.commit(1, true));
    assert(m.before.count == 1 && !strcmp(m.before.rows[0].name, "West"));
    // The remaining entry is global. Changing the active region invalidates
    // the open draft even though that same entry is visible in both regions.
    assert(!m.open(14300000, 2, true) && m.selected == 1);
    m.draft.region = 0;
    m.draft.colour = 4;
    assert(!m.commit(2, false));
    assert(!m.open(14300000, 3, true) && m.selected == 1);
    assert(m.commit(2, true) && m.commit(2, false));
    strcpy(m.draft.name, "Net");
    assert(!m.commit(3, false) && m.before.rows[0].colour == 4 && !m.before.rows[0].region);
    assert(!m.open(14300001, 3, true) && !m.selected && m.draft.hz == 14300001);
    assert(!m.save_name("Exact", 3));
    m.draft.hz = 14300000;
    assert(m.commit(3, false) && custom_markers_current()->rows[1].hz == 14300001);
    assert(!m.open(7047500, 3, true) && !m.selected && m.draft.hz == 7047500);
    assert(m.before.count == 2 && m.before.rows[1].hz == 14300001);
    custom_marker_list_t empty{};
    assert(!custom_markers_save(&m.before, &empty));
    cfg_sm.p_custom_marks.set(1);
    assert(cfg_sm.cp_fg_freq.get() == dial);
}

static void save() {
    assert(cfg_sm.p_custom_marks.get() && !cfg_sm.p_call_marks.get());
    assert(!cfg_sm.p_channel_marks.get());
    assert(!cfg_sm.p_marker_hold.get());
    shortcut();
    custom_marker_list_t empty = *custom_markers_current();
    assert(!empty.count);
    check_calling();
    assert(request(R"({"cmd":"markers_set","region":2,"before":[],"rows":[[1,"West",2,3]]})",
                   false).find("Reload") != std::string::npos);
    assert(!custom_markers_current()->count);
    custom_marker_list_t draft{1, {{14300000, "Maritime Net", 0, 3}}};
    int dial = cfg_sm.cp_fg_freq.get();
    assert(!custom_markers_save(&empty, &draft));
    std::string rows = R"([[14300000,"Maritime Net",0,3]])";
    std::string answer = read_list();
    assert(answer.find(rows) != std::string::npos);
    assert(put("[]", "[]", false).find("Reload") != std::string::npos);
    for (auto bad : {"null", "{}", "[[]]", "[[1.2,\"Test\",0,0]]", "[[0,\"Zero\",0,0]]",
                     "[[2147483648,\"Big\",0,0]]", "[[1,\"\",1,0]]", "[[1,\"=A1\",1,0]]",
                     "[[1,\"A\\nB\",0,0]]", "[[1,\"Test\",0,6]]", "[[1,\"Test\",4,2]]",
                     "[[1,\"Test\",true,0]]", "[[1,\"1234567890123456789012345\",0,0]]",
                     "[[1,\"All\",0,0],[1,\"Here\",2,0]]"}) {
        put(rows, bad, false);
        assert(read_list() == answer);
    }
    unsaved = true;
    put(rows, "[]", false);
    unsaved = false;
    assert(read_list() == answer);
    std::string full = "[";
    for (int i = 0; i < MARKER_LIMIT; i++) {
        if (i) full += ",";
        full += "[" + std::to_string(INT32_MAX - i) + ",\"" + std::string(24, 'A') + "\",0,5]";
    }
    put(rows, full + ",[1,\"Overflow\",0,0]]", false);
    full += "]";
    put(rows, full, true);
    assert(read_list().find(full) != std::string::npos);
    MarkerSelection m{};
    assert(!m.open(INT32_MAX, 2, true) && m.selected == 1);
    strcpy(m.draft.name, "Full list");
    assert(!m.commit(2, false) && m.before.count == MARKER_LIMIT && m.before.rows[0].colour == 5);
    strcpy(m.draft.name, "AAAAAAAAAAAAAAAAAAAAAAAA");
    assert(!m.commit(2, false));
    assert(m.open(12345678, 2, true) && custom_markers_current()->count == MARKER_LIMIT);
    put(full, R"([[7090000,"Grænn, \"DX\"",1,5],[7090000,"West",2,3]])", true);
    assert(custom_markers_save(&draft, &empty));  // old radio editor after web edit
    assert(cfg_sm.cp_fg_freq.get() == dial);
    cfg_sm.p_custom_marks.set(0);
    cfg_sm.p_channel_marks.set(1);
    cfg_sm.p_call_marks.set(1);
    cfg_sm.p_marker_hold.set(1);
}

int main(int argc, char **argv) {
    assert(argc == 3);
    sqlite3 *database = nullptr;
    assert(sqlite3_open_v2(argv[2], &database, SQLITE_OPEN_READWRITE, nullptr) == SQLITE_OK);
    assert(cfg_db_init(database));
    cfg_sm.init_load(nullptr);
    std::string mode(argv[1]);
    if (mode == "save") save();
    if (mode == "reload") {
        assert(cfg_sm.p_channel_marks.get());
        assert(!cfg_sm.p_custom_marks.get() && cfg_sm.p_call_marks.get() && cfg_sm.p_marker_hold.get());
        auto existing = *custom_markers_current();
        assert(existing.count == 2 && !strcmp(existing.rows[0].name, "Grænn, \"DX\""));
        assert(existing.rows[0].colour == 5 && existing.rows[1].region == 2);
        MarkerSelection edit{};
        assert(!edit.open(7090000, 1, true) && edit.selected == 1);
        ++edit.draft.hz;
        assert(!edit.commit(1, false));
        assert(edit.before.rows[0].hz == 7090001 && !strcmp(edit.before.rows[0].name, existing.rows[0].name));
        assert(edit.before.rows[0].colour == 5 && edit.before.rows[1].hz == 7090000);
        custom_marker_list_t empty{};
        assert(!custom_markers_save(&edit.before, &empty));
    }
    if (mode == "empty") assert(custom_markers_current()->count == 0);
    if (mode == "damaged") {
        assert(!custom_markers_current());
        request(R"({"cmd":"markers_get"})", false);
        check_calling();
        put("[]", "[]", false);
        assert(cfg_sm.p_marker_list.get() == "broken");
    }
    cfg_sm.flush_all();
    cfg_db_shutdown();
    assert(sqlite3_close(database) == SQLITE_OK);
}
