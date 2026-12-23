// SPDX-License-Identifier: LGPL-2.1-or-later
// Real marker and settings code, with a temporary params.db and no hardware.
#include "cfg/settings_manager.h"
#include "custom_markers.h"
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
    return request("{\"cmd\":\"markers_set\",\"before\":" + before + ",\"rows\":" + after + "}", ok);
}

static void shortcut() {
    MarkerSelection m{};
    int dial = cfg_sm.cp_fg_freq.get();
    assert(!m.open(14300000, 1, false));
    assert(!m.selected && !m.before.count && m.draft.hz == 14300000);
    unsaved = true;
    assert(m.open(14300000, 1, true) && !custom_markers_current()->count);
    unsaved = false;
    assert(!m.open(14300000, 1, true));
    assert(m.just_added && m.selected == 1 && !strcmp(m.draft.name, "14.300 MHz"));
    assert(m.draft.region == 1 && m.before.count == 1);
    // A repeat hold offers the saved entry, even with the overlay hidden.
    cfg_sm.p_custom_marks.set(0);
    assert(!m.open(14300000, 1, true) && !m.just_added && m.selected == 1);
    assert(!m.open(14300000, 2, true) && m.just_added && m.selected == 2);
    assert(!m.open(14300000, 1, true) && m.selected == 1 && m.before.count == 2);
    auto edited = m.before;
    strcpy(edited.rows[0].name, "Net");
    assert(!custom_markers_save(&m.before, &edited));
    assert(!m.open(14300000, 1, true) && !strcmp(m.draft.name, "Net") && !m.just_added);
    // Remove only the selected entry, then make the other entry global.
    auto remaining = m.before;
    remaining.rows[0] = remaining.rows[1];
    remaining.rows[0].region = 0;
    remaining.count--;
    assert(!custom_markers_save(&m.before, &remaining));
    assert(!m.open(14300000, 3, true) && !m.just_added && m.selected == 1);
    assert(!m.open(14300001, 3, true) && m.just_added && !strcmp(m.draft.name, "14.300001 MHz"));
    assert(!m.open(7047500, 3, true) && m.just_added && !strcmp(m.draft.name, "7.0475 MHz"));
    custom_marker_list_t empty{};
    assert(!custom_markers_save(&m.before, &empty));
    cfg_sm.p_custom_marks.set(1);
    assert(cfg_sm.cp_fg_freq.get() == dial);
}

static void save() {
    assert(cfg_sm.p_custom_marks.get() && !cfg_sm.p_call_marks.get());
    assert(!cfg_sm.p_marker_hold.get());
    shortcut();
    custom_marker_list_t empty = *custom_markers_current();
    assert(!empty.count);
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
    assert(!m.open(INT32_MAX, 2, true) && m.selected == 1 && !m.just_added);
    assert(m.open(12345678, 2, true) && custom_markers_current()->count == MARKER_LIMIT);
    put(full, R"([[7090000,"Grænn, \"DX\"",1,5],[7090000,"West",2,3]])", true);
    assert(custom_markers_save(&draft, &empty));  // old radio editor after web edit
    assert(cfg_sm.cp_fg_freq.get() == dial);
    cfg_sm.p_custom_marks.set(0);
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
        assert(!cfg_sm.p_custom_marks.get() && cfg_sm.p_call_marks.get() && cfg_sm.p_marker_hold.get());
        auto existing = *custom_markers_current();
        assert(existing.count == 2 && !strcmp(existing.rows[0].name, "Grænn, \"DX\""));
        assert(existing.rows[0].colour == 5 && existing.rows[1].region == 2);
        auto edited = existing;
        edited.rows[0].hz++;
        assert(!custom_markers_save(&existing, &edited));
        custom_marker_list_t empty{};
        assert(!custom_markers_save(&edited, &empty));
    }
    if (mode == "empty") assert(custom_markers_current()->count == 0);
    if (mode == "damaged") {
        assert(!custom_markers_current());
        request(R"({"cmd":"markers_get"})", false);
        put("[]", "[]", false);
        assert(cfg_sm.p_marker_list.get() == "broken");
    }
    cfg_sm.flush_all();
    cfg_db_shutdown();
    assert(sqlite3_close(database) == SQLITE_OK);
}
