/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Host test of KEY Iambic's default (#109). The real settings on a database made from sql/params.sql, each start of
 *  the radio a SettingsManager of its own on it (init_load, as params_init does before radio.c sends the KEY settings
 *  to the base), the rows read back after the pending writes are flushed. The cases:
 *  - a radio that never changed Iambic, new or updated (no row): B, and a start writes no row;
 *  - a radio set to A, or to B, on an earlier version (its row): keeps it;
 *  - Iambic changed as the KEY button does: the row, and the next start has it, A too;
 *  - Ultimatic (#530), in the row or set: kept on an X6200, B on an X6100, whose base is never to get it;
 *  - the KEY button itself (src/button_bar.cpp) with its press, and the knob's line (src/radio_controls.cpp), on a
 *    base without Ultimatic and on one that has it: B for a stored Ultimatic from the start, and Ultimatic, on the
 *    screen too, once an X6200's extended page is found late.
 *    iambic_default_x6100 / iambic_default_x6200 <params.sql>
 */

#include "cfg/settings_manager.h"
#include "cfg/settings_manager_api.h"
#include "i18n.h"
#include "radio_controls.h"

#include <sqlite3.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>

#define NONE (-999)

static sqlite3 *db;
static int      fails, checks;

static void check(bool ok, const char *what, long v) {
    checks++;
    if (!ok) {
        fails++;
        printf("FAIL %s: %ld\n", what, v);
    }
}

static void exec(const std::string &q) {
    char *err = nullptr;

    if (sqlite3_exec(db, q.c_str(), nullptr, nullptr, &err) != SQLITE_OK) {
        printf("SQL failed: %s\n", err ? err : "?");
        exit(2);
    }
}

/* The stored value, NONE without a row; the pending writes flushed first, as the flush thread does */
static int row(SettingsManager &sm) {
    sqlite3_stmt *st;
    int           v = NONE;

    sm.flush_all();
    sqlite3_prepare_v2(db, "SELECT val FROM params WHERE name = 'iambic_mode'", -1, &st, nullptr);
    if (sqlite3_step(st) == SQLITE_ROW) v = sqlite3_column_int(st, 0);
    sqlite3_finalize(st);
    return v;
}

/* A start of the radio on the database as it is */
static std::unique_ptr<SettingsManager> start() {
    auto sm = std::make_unique<SettingsManager>();

    sm->init_load(nullptr);
    return sm;
}

/* The KEY button (controls_cycle_key_iambic_mode) */
static void toggle(SettingsManager &sm) {
    sm.p_iambic_mode.set(sm.p_iambic_mode.get() == radio_iambic_a ? radio_iambic_b : radio_iambic_a);
}

/* ---- What KEY > Iambic shows and chooses on the base in the radio (#530) ---- */

/* The KEY button itself and what makes it, cut from src/button_bar.cpp (see the Makefile) */
using label_fn_t = const char *(*)();
using action_t   = void (*)(button_data_t *);

static void knob_press(button_data_t *) {}
static void knob_bind_hold(button_data_t *) {}

#include "build/key_button.inc"

/* What the base can do, as radio.c has it (radio_caps) and tells the settings (cfg_hw_caps_set) */
static uint32_t caps;

extern "C" uint32_t radio_caps(void) {
    return caps;
}

static void base(uint32_t now) {
    caps = now;
    cfg_hw_caps_set(now);
}

/* The key's label, its two lines as one */
static std::string label() {
    std::string s = btn_iambic.label_fn();

    std::replace(s.begin(), s.end(), '\n', ' ');
    return s;
}

/* The key on the screen, as the bar draws it: its label as its page comes up, and again each time what it follows
 * changes (slot_refresh, label_changed_cb) */
static std::string on_screen;

static void draw(Subject *, void *) {
    on_screen = label();
}

/* The knob on Iambic turned by diff: its line */
static std::string knob_line(int diff) {
    std::string line(64, '\0');

    controls_encoder_update(CTRL_IAMBIC_MODE, diff, line);
    return line.c_str();
}

static void reads(const std::string &got, const std::string &want, const char *what) {
    checks++;
    if (got != want) {
        fails++;
        printf("FAIL %s: \"%s\", not \"%s\"\n", what, got.c_str(), want.c_str());
    }
}

static const std::string A = "Iambic: A mode", B = "Iambic: B mode", U = "Iambic: Ultimatic mode";

static void pressed(const std::string &want, const char *what) {
    btn_iambic.press(&btn_iambic);
    reads(label(), want, what);
}

/* ultimatic: what a stored Ultimatic is on this radio */
static void key_button(int32_t ultimatic) {
    exec("UPDATE params SET val = 2 WHERE name = 'iambic_mode'");
    cfg_sm.init_load(nullptr);

    /* An X6100, or an X6200 whose base lacks it: Xiegu's, gdyuldin's before 1.1.0, or one whose page is not found yet */
    base(0);
    draw(nullptr, nullptr);
    reads(on_screen, B, "Ultimatic stored, a base without it: the key from the start");
    reads(knob_line(0), "Iambic mode: B", "Ultimatic stored, a base without it: the knob's line");
    check(cfg_sm.p_iambic_mode.get() == ultimatic, "shown as B: the setting as it was", cfg_sm.p_iambic_mode.get());

    /* The page found late, the key on the screen */
    if (ultimatic == radio_iambic_ultimatic) {
        Subscription shown(btn_iambic.subj->subscribe(draw));

        base(HW_CAP_ULTIMATIC);
        reads(on_screen, U, "the page found late: the key on the screen");
        reads(knob_line(0), "Iambic mode: Ultimatic", "the page found late: the knob's line");
        pressed(A, "a base with Ultimatic: a press");
        reads(on_screen, A, "a base with Ultimatic: a press, on the screen");
        pressed(B, "a base with Ultimatic: a second press");
        pressed(U, "a base with Ultimatic: a third press");
        reads(knob_line(-1), "Iambic mode: B", "a base with Ultimatic: the knob a step back");
        reads(knob_line(1), "Iambic mode: Ultimatic", "a base with Ultimatic: the knob a step on");
        base(0);
    }

    /* A press and a step of the knob go on from the B shown, over A and B alone */
    pressed(A, "Ultimatic stored, a base without it: a press");
    pressed(B, "a base without Ultimatic: a second press");
    pressed(A, "a base without Ultimatic: a third press");
    for (int diff : {1, -1}) {
        cfg_sm.p_iambic_mode.set(radio_iambic_ultimatic);
        reads(knob_line(diff), "Iambic mode: A", "Ultimatic stored, a base without it: the knob a step");
        reads(knob_line(diff), "Iambic mode: B", "a base without Ultimatic: the knob a second step");
        check(cfg_sm.p_iambic_mode.get() == radio_iambic_b, "the knob's B: stored", cfg_sm.p_iambic_mode.get());
    }
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "usage: iambic_default_test <params.sql>\n");
        return 2;
    }
    std::ifstream     f(argv[1]);
    std::stringstream sql;

    sql << f.rdbuf();
    check(f.good() && sqlite3_open(":memory:", &db) == SQLITE_OK, "params.sql and the database opened", 0);
    exec(sql.str());
    check(cfg_db_init(db), "cfg_db_init", 0);

    /* Never changed: a new database has no row, nor has a radio updated without a change */
    {
        auto sm = start();
        check(sm->p_iambic_mode.get() == radio_iambic_b, "never changed: B", sm->p_iambic_mode.get());
        check(row(*sm) == NONE, "never changed: no row from a start", row(*sm));
        sm->p_key_speed.set(25);
        check(row(*sm) == NONE, "another KEY setting changed: still no row", row(*sm));
    }

    /* Set to A on an earlier version, where A was the start: B and back, the row 0 */
    exec("INSERT INTO params VALUES ('iambic_mode', 0)");
    {
        auto sm = start();
        check(sm->p_iambic_mode.get() == radio_iambic_a, "set to A: keeps A", sm->p_iambic_mode.get());
        check(row(*sm) == radio_iambic_a, "set to A: its row as it was", row(*sm));
    }

    /* Set to B on an earlier version */
    exec("UPDATE params SET val = 1 WHERE name = 'iambic_mode'");
    {
        auto sm = start();
        check(sm->p_iambic_mode.get() == radio_iambic_b, "set to B: keeps B", sm->p_iambic_mode.get());
    }

    /* Changed on this version, from the start B: A stays A at the next start, and B again stays B */
    exec("DELETE FROM params WHERE name = 'iambic_mode'");
    {
        auto sm = start();
        toggle(*sm);
        check(sm->p_iambic_mode.get() == radio_iambic_a, "the KEY button from B: A", sm->p_iambic_mode.get());
        check(row(*sm) == radio_iambic_a, "the KEY button to A: its row", row(*sm));
    }
    {
        auto sm = start();
        check(sm->p_iambic_mode.get() == radio_iambic_a, "A after the next start", sm->p_iambic_mode.get());
        toggle(*sm);
        check(row(*sm) == radio_iambic_b, "the KEY button back to B: its row", row(*sm));
    }
    {
        auto sm = start();
        check(sm->p_iambic_mode.get() == radio_iambic_b, "B after the next start", sm->p_iambic_mode.get());
    }

    /* Ultimatic in the row, as an X6200's backup brings it, and set by hand: B on an X6100 */
#ifdef BOARD_X6200
    const int32_t ultimatic = radio_iambic_ultimatic;
#else
    const int32_t ultimatic = radio_iambic_b;
#endif
    exec("UPDATE params SET val = 2 WHERE name = 'iambic_mode'");
    {
        auto sm = start();
        check(sm->p_iambic_mode.get() == ultimatic, "Ultimatic in the row", sm->p_iambic_mode.get());
        sm->p_iambic_mode.set(radio_iambic_a);
        sm->p_iambic_mode.set(radio_iambic_ultimatic);
        check(sm->p_iambic_mode.get() == ultimatic, "set to Ultimatic", sm->p_iambic_mode.get());
        check(row(*sm) == ultimatic, "set to Ultimatic: its row", row(*sm));
    }
    key_button(ultimatic);

    printf("iambic_default (%s): %d checks, %d failed\n",
#ifdef BOARD_X6200
           "X6200",
#else
           "X6100",
#endif
           checks, fails);
    return fails != 0;
}
