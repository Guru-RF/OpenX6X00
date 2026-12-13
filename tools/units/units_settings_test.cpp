/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Host test of Units' setting (#442, #397, tools/units): the real src/cfg on a database made in memory from
 *  sql/params.sql, a SettingsManager of its own on it at each start of the radio, as tools/iambic_default, and
 *  src/units.c reading it through the setting's handle (cfg_units, as cfg_api_init points it on the radio):
 *  - a radio updated from before, Weather units US and FT8/FT4 info Country + mi set then: no Units row, Per app, both
 *    kept, nothing written for Units at the start;
 *  - US, Metric and Per app again, each stored and read back at the next start; Weather units' own row untouched;
 *  - rows that are no choice (7, -2, a text): Per app.
 */
#include "cfg/settings_manager.h"
#include "cfg/cfg_api.h"
#include "units.h"

#include <sqlite3.h>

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

/* The stored value of name, NONE without a row; the pending writes flushed first, as the flush thread does */
static int row(SettingsManager &sm, const char *name) {
    sqlite3_stmt *st;
    int           v = NONE;

    sm.flush_all();
    sqlite3_prepare_v2(db, "SELECT val FROM params WHERE name = ?", -1, &st, nullptr);
    sqlite3_bind_text(st, 1, name, -1, SQLITE_STATIC);
    if (sqlite3_step(st) == SQLITE_ROW) v = sqlite3_column_int(st, 0);
    sqlite3_finalize(st);
    return v;
}

/* A start of the radio on the database as it is, Units' handle on its setting as cfg_api_init points it */
static std::unique_ptr<SettingsManager> start() {
    auto sm = std::make_unique<SettingsManager>();

    sm->init_load(nullptr);
    cfg_units = &sm->p_units;
    return sm;
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "usage: units_settings_test <params.sql>\n");
        return 2;
    }
    std::ifstream     f(argv[1]);
    std::stringstream sql;

    sql << f.rdbuf();
    check(f.good() && sqlite3_open(":memory:", &db) == SQLITE_OK, "params.sql and the database opened", 0);
    exec(sql.str());
    check(cfg_db_init(db), "cfg_db_init", 0);

    /* A radio updated from before: Weather units US and FT8/FT4 info Country + mi, chosen then; Units never there */
    exec("INSERT OR REPLACE INTO params(name, val) VALUES('meteo_units', 1)");
    exec("INSERT OR REPLACE INTO params(name, val) VALUES('ft8_info', 4)");
    {
        auto sm = start();
        check(sm->p_units.get() == UNITS_APP, "updated from before: Per app", sm->p_units.get());
        check(row(*sm, "units") == NONE, "updated from before: no Units row written", row(*sm, "units"));
        check(sm->p_meteo_units.get() == 1, "Weather units US kept", sm->p_meteo_units.get());
        check(sm->p_ft8_info.get() == 4, "FT8/FT4 info Country + mi kept", sm->p_ft8_info.get());
        check(units_global() == UNITS_APP, "units.c: Per app", units_global());
        check(units_us(sm->p_meteo_units.get() == 1), "Weather: US as before", 0);
        check(!units_us(false), "JS8, Flights, Field Ops: km as before", 0);
        sm->p_units.set(UNITS_US);
        check(row(*sm, "units") == UNITS_US, "US stored", row(*sm, "units"));
    }
    {
        auto sm = start();
        check(sm->p_units.get() == UNITS_US, "US after the next start", sm->p_units.get());
        check(units_us(false), "US: the apps without their own choice in miles", 0);
        sm->p_units.set(UNITS_METRIC);
        check(row(*sm, "units") == UNITS_METRIC, "Metric stored", row(*sm, "units"));
        check(!units_us(sm->p_meteo_units.get() == 1), "Metric over Weather units US", 0);
        check(row(*sm, "meteo_units") == 1, "Weather units' own row untouched", row(*sm, "meteo_units"));
        check(row(*sm, "ft8_info") == 4, "FT8/FT4 info's own row untouched", row(*sm, "ft8_info"));
    }
    {
        auto sm = start();
        check(sm->p_units.get() == UNITS_METRIC, "Metric after the next start", sm->p_units.get());
        sm->p_units.set(UNITS_APP);
        check(row(*sm, "units") == UNITS_APP, "Per app stored", row(*sm, "units"));
    }
    {
        auto sm = start();
        check(sm->p_units.get() == UNITS_APP, "Per app after the next start", sm->p_units.get());
        check(units_us(sm->p_meteo_units.get() == 1) && !units_us(false), "Per app again: each app as before", 0);
    }

    /* Rows that are no choice (written by hand, or by a later version with more): Per app */
    static const char *const bad[] = {"7", "-2", "'US'"};
    for (const char *b : bad) {
        exec(std::string("UPDATE params SET val = ") + b + " WHERE name = 'units'");
        auto        sm = start();
        std::string what = std::string("row ") + b + ": Per app";
        check(sm->p_units.get() == UNITS_APP && units_global() == UNITS_APP, what.c_str(), sm->p_units.get());
        check(units_us(true) && !units_us(false), (what + ", each app its own").c_str(), 0);
    }

    printf("units_settings (%s): %d checks, %d failed\n",
#ifdef BOARD_X6200
           "X6200",
#else
           "X6100",
#endif
           checks, fails);
    return fails != 0;
}
