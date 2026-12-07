/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * Band lookup must give the same answer regardless of the last frequency,
 * an ID lookup, or the band keys. Use the real database implementation and
 * default schema, including Region 2's overlap with the broadcast bands.
 */

#include "cfg/db.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

static sqlite3 *db;
static int cases, bad, statements;

static void check(bool ok, const char *what) {
    cases++;
    if (!ok) {
        std::printf("WRONG %s\n", what);
        bad++;
    }
}

static bool sql(const char *text) {
    char *error = nullptr;
    int rc = sqlite3_exec(db, text, nullptr, nullptr, &error);
    if (rc != SQLITE_OK)
        std::printf("SQL: %s\n", error ? error : sqlite3_errmsg(db));
    sqlite3_free(error);
    return rc == SQLITE_OK;
}

static bool reset_cache() {
    BandsTable::Shutdown();
    return BandsTable::Init(db);
}

static void band(uint32_t freq, int32_t id, const char *what) {
    auto r = BandsTable::get_by_freq(freq);
    bool ok = r.rc == SUCCESS && r.value.id == id;
    check(ok, what);
    if (!ok)
        std::printf("  %u Hz: rc=%d, id=%d, expected id=%d\n", freq, r.rc, r.value.id, id);
}

static void approach(uint32_t from, uint32_t to, int32_t id, const char *what) {
    check(reset_cache(), "reset lookup cache");
    BandsTable::get_by_freq(from);
    band(to, id, what);
}

static int trace(unsigned event, void *, void *, void *) {
    if (event == SQLITE_TRACE_STMT) statements++;
    return 0;
}

int main(int argc, char **argv) {
    if (argc != 2) {
        std::fprintf(stderr, "Usage: %s path/to/sql/params.sql\n", argv[0]);
        return 2;
    }
    std::ifstream input(argv[1]);
    std::string schema((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    if (schema.empty() || sqlite3_open(":memory:", &db) != SQLITE_OK || !sql(schema.c_str()) ||
        !BandsTable::Init(db)) {
        std::fprintf(stderr, "Could not initialize the test database\n");
        return 2;
    }

    auto zero = BandsTable::get_by_freq(0);
    check(zero.rc == SUCCESS && zero.value.id == BAND_UNDEFINED && zero.value.start_freq == 0 &&
              zero.value.stop_freq == 1810000,
          "the first zero-frequency lookup loads the gap instead of an empty cache");

    approach(6900000, 7000000, 3, "enter 40m CW at the upper edge of a gap");
    approach(7510000, 7500000, 103, "enter Broadcast 41m at the lower edge of a gap");
    approach(7039000, 7040000, 4, "40m shared edge selects SSB when tuning up");
    approach(7041000, 7040000, 4, "40m shared edge selects SSB when tuning down");
    approach(7400000, 7200000, 4, "active 40m wins the shared broadcast edge from above");
    approach(7100000, 7200000, 4, "active 40m wins the shared broadcast edge from below");
    approach(1500000, 1810000, 1, "enter the lowest band from the lower unbounded gap");
    approach(55000000, 53900000, 12, "enter 6m from the upper unbounded gap");

    band(7250000, 103, "Region 1: 7.25 MHz is Broadcast 41m");
    check(BandsTable::follow_region(1, 2) > 0, "change the default edges to Region 2");
    band(7250000, 4, "region change invalidates the same-frequency result");
    approach(7400000, 7250000, 4, "Region 2: active 40m wins inside Broadcast 41m");
    approach(7100000, 7250000, 4, "Region 2: approach the overlap from the amateur band");
    approach(7400000, 7300000, 4, "Region 2: active 40m wins at its upper edge");
    approach(7250000, 7400000, 103, "leave the Region 2 amateur band for broadcast");

    band(7250000, 4, "prime the frequency cache before an ID lookup");
    auto by_id = BandsTable::get_by_id(103);
    check(by_id.rc == SUCCESS && by_id.value.id == 103, "ID lookup can select the broadcast band");
    band(7250000, 4, "ID lookup must not replace the cached answer for 7.25 MHz");
    by_id = BandsTable::get_by_id(100);
    check(by_id.rc == SUCCESS && by_id.value.id == 100, "select Broadcast 75m by ID");
    band(3950000, 2, "Region 2: active 80m wins over a broadcast band selected by ID");

    band(7250000, 4, "prime the frequency cache before a band-key lookup");
    auto next = BandsTable::next(4, 7250000, true);
    check(next.rc == SUCCESS && next.value.id == 5, "band up finds 30m");
    band(7250000, 4, "band up must not replace the cached answer for 7.25 MHz");
    next = BandsTable::next(4, 7100000, false);
    check(next.rc == SUCCESS && next.value.id == 3, "band down finds 40m CW");
    band(7040000, 4, "a band-key lookup does not change shared-edge precedence");

    check(reset_cache(), "reset before checking repeated lookups");
    sqlite3_trace_v2(db, SQLITE_TRACE_STMT, trace, nullptr);
    statements = 0;
    band(7250000, 4, "first lookup of the exact frequency");
    int first = statements;
    check(first > 0, "the initial lookup executes SQL");
    band(7250000, 4, "repeated lookup gives the same band");
    check(statements == first, "repeated exact-frequency lookup still uses the cache");
    by_id = BandsTable::get_by_id(4);
    check(by_id.rc == SUCCESS && by_id.value.id == 4, "ID cache remains available");
    band(7250000, 4, "an ID cache hit preserves the exact-frequency result");
    check(statements == first, "ID cache hit does not discard a valid frequency cache");
    sqlite3_trace_v2(db, 0, nullptr, nullptr);

    check(reset_cache(), "shutdown/init invalidates frequency cache state");
    band(7250000, 4, "same frequency after shutdown/init loads the actual band");
    check(BandsTable::follow_region(2, 1) > 0, "restore Region 1 edges");
    band(7250000, 103, "returning to Region 1 invalidates the same-frequency result");

    check(sql("INSERT INTO bands VALUES(400, 'Custom active', 7060000, 7080000, 1),"
              "(401, 'Custom inactive', 7090000, 7150000, 0)"),
          "add overlapping custom bands");
    approach(7050000, 7070000, 400, "higher ID wins where active bands overlap");
    approach(7070000, 7050000, 4, "leaving a custom active band restores 40m SSB");
    by_id = BandsTable::get_by_id(401);
    check(by_id.rc == SUCCESS && by_id.value.id == 401, "inactive custom band is addressable by ID");
    band(7100000, 4, "an inactive non-broadcast band is excluded from frequency lookup");

    BandsTable::Shutdown();
    sqlite3_close(db);
    std::printf("band cache: %d checks, %d failed\n", cases, bad);
    return bad != 0;
}
