/**
 * Work with params table on DB (new cfg version).
 * The sqlite3 connection and prepared statements are shared with the
 * template-based cfg_param_load/cfg_param_save defined in db.h.
 *
 * Each statement group lives as inline-static fields of its table class
 * (stmt + guarding mutex + cached :name/:id/:val parameter indices) with a
 * common prefix per group. Indices are resolved once at Init via
 * sqlite3_bind_parameter_index() and reused on every bind, which avoids
 * per-call name lookups.
 */
#include "db.h"

#include "../lvgl/lvgl.h"
#include <pthread.h>
#include <stdlib.h>

// ---------------------------------------------------------------------------
// ParamsTable
// ---------------------------------------------------------------------------

bool ParamsTable::Init(sqlite3 *database) {
    if (db_) {
        LV_LOG_ERROR("Repeated ParamsTable initialization");
        return false;
    }
    db_ = database;

    int rc;
    rc = sqlite3_prepare_v2(db_, "SELECT val FROM params WHERE name = :name", -1, &load_stmt_, 0);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed prepare read statement: %s", sqlite3_errmsg(db_));
        db_ = nullptr;
        return false;
    }
    load_name_param_index_ = sqlite3_bind_parameter_index(load_stmt_, ":name");

    rc = sqlite3_prepare_v2(db_, "INSERT OR REPLACE INTO params(name, val) VALUES(:name, :val)", -1, &save_stmt_, 0);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed prepare write statement: %s", sqlite3_errmsg(db_));
        sqlite3_finalize(load_stmt_);
        load_stmt_             = nullptr;
        load_name_param_index_ = 0;
        db_                    = nullptr;
        return false;
    }
    save_name_param_index_ = sqlite3_bind_parameter_index(save_stmt_, ":name");
    save_val_param_index_  = sqlite3_bind_parameter_index(save_stmt_, ":val");
    return true;
}

void ParamsTable::Shutdown() {
    if (load_stmt_) {
        sqlite3_finalize(load_stmt_);
        load_stmt_ = nullptr;
    }
    if (save_stmt_) {
        sqlite3_finalize(save_stmt_);
        save_stmt_ = nullptr;
    }
    load_name_param_index_ = 0;
    save_name_param_index_ = 0;
    save_val_param_index_  = 0;
    db_                    = nullptr;
}

// ---------------------------------------------------------------------------
// BandsTable
// ---------------------------------------------------------------------------

bool BandsTable::Init(sqlite3 *database) {
    if (db_) {
        LV_LOG_ERROR("Repeated BandsTable initialization");
        return false;
    }
    db_ = database;

    int rc;

    rc = sqlite3_prepare_v2(db_, "SELECT name, start_freq, stop_freq, type FROM bands WHERE id = :id", -1,
                            &get_band_by_id_stmt_, 0);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed prepare get_band_by_id statement: %s", sqlite3_errmsg(db_));
        db_ = nullptr;
        return false;
    }
    get_band_by_id_id_param_index_ = sqlite3_bind_parameter_index(get_band_by_id_stmt_, ":id");

    rc = sqlite3_prepare_v2(
        db_,
        /* The band a frequency lies in: the active ones and the broadcast bands (ids 100-199, inactive: the band
         * keys skip them), which were gaps sharing one saved mode, LSB from the first visit on (issue #9). An
         * active band wins where they touch (40m SSB and Broadcast 41m at 7.2 MHz) */
        "SELECT * FROM (SELECT id, name, start_freq, stop_freq, type FROM bands WHERE "
        "   (:freq >= start_freq) AND (:freq <= stop_freq) AND (type = 1 OR id BETWEEN 100 AND 199) "
        "UNION SELECT * FROM ("
        "   SELECT NULL, NULL, a.stop_freq, b.start_freq, NULL FROM ("
        "       SELECT stop_freq FROM bands WHERE :freq > stop_freq AND (type = 1 OR id BETWEEN 100 AND 199) "
        "       ORDER BY stop_freq DESC LIMIT 1"
        "   ) AS a FULL OUTER JOIN ("
        "       SELECT start_freq FROM bands WHERE :freq < start_freq AND (type = 1 OR id BETWEEN 100 AND 199) "
        "       ORDER BY start_freq LIMIT 1"
        "   ) AS b"
        ")) ORDER BY id IS NULL, type DESC, id DESC LIMIT 1",
        -1, &get_band_by_freq_stmt_, 0);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed prepare get_band_by_freq statement: %s", sqlite3_errmsg(db_));
        sqlite3_finalize(get_band_by_id_stmt_);
        get_band_by_id_stmt_ = nullptr;
        db_                  = nullptr;
        return false;
    }
    get_band_by_freq_freq_param_index_ = sqlite3_bind_parameter_index(get_band_by_freq_stmt_, ":freq");

    rc = sqlite3_prepare_v2(db_,
                            "SELECT id, name, start_freq, stop_freq, type FROM bands "
                            "WHERE :freq <= start_freq AND id != :id AND type = 1 ORDER BY start_freq LIMIT 1",
                            -1, &get_band_up_stmt_, 0);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed prepare get_band_up statement: %s", sqlite3_errmsg(db_));
        sqlite3_finalize(get_band_by_id_stmt_);
        sqlite3_finalize(get_band_by_freq_stmt_);
        get_band_by_id_stmt_   = nullptr;
        get_band_by_freq_stmt_ = nullptr;
        db_                    = nullptr;
        return false;
    }
    get_band_up_freq_param_index_ = sqlite3_bind_parameter_index(get_band_up_stmt_, ":freq");
    get_band_up_id_param_index_   = sqlite3_bind_parameter_index(get_band_up_stmt_, ":id");

    rc = sqlite3_prepare_v2(db_,
                            "SELECT id, name, start_freq, stop_freq, type FROM bands "
                            "WHERE :freq >= stop_freq AND id != :id AND type = 1 ORDER BY start_freq DESC LIMIT 1",
                            -1, &get_band_down_stmt_, 0);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed prepare get_band_down statement: %s", sqlite3_errmsg(db_));
        sqlite3_finalize(get_band_by_id_stmt_);
        sqlite3_finalize(get_band_by_freq_stmt_);
        sqlite3_finalize(get_band_up_stmt_);
        get_band_by_id_stmt_   = nullptr;
        get_band_by_freq_stmt_ = nullptr;
        get_band_up_stmt_      = nullptr;
        db_                    = nullptr;
        return false;
    }
    get_band_down_freq_param_index_ = sqlite3_bind_parameter_index(get_band_down_stmt_, ":freq");
    get_band_down_id_param_index_   = sqlite3_bind_parameter_index(get_band_down_stmt_, ":id");

    rc = sqlite3_prepare_v2(db_, "SELECT id, name, start_freq, stop_freq, type FROM bands ORDER BY start_freq", -1,
                            &read_all_bands_stmt_, 0);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed prepare read_all_bands statement: %s", sqlite3_errmsg(db_));
        sqlite3_finalize(get_band_by_id_stmt_);
        sqlite3_finalize(get_band_by_freq_stmt_);
        sqlite3_finalize(get_band_up_stmt_);
        sqlite3_finalize(get_band_down_stmt_);
        get_band_by_id_stmt_   = nullptr;
        get_band_by_freq_stmt_ = nullptr;
        get_band_up_stmt_      = nullptr;
        get_band_down_stmt_    = nullptr;
        db_                    = nullptr;
        return false;
    }
    // The web Bands page orders by start frequency and skips broken edges. For the label,
    // an unticked row has the same priority as a ticked one, unlike get_by_freq().
    rc = sqlite3_prepare_v2(db_, "SELECT name FROM bands WHERE start_freq < stop_freq "
                                 "AND ?1 BETWEEN start_freq AND stop_freq ORDER BY start_freq, id LIMIT 1",
                            -1, &name_at_stmt_, nullptr);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed prepare band name statement: %s", sqlite3_errmsg(db_));
        Shutdown();
        return false;
    }
    return true;
}

void BandsTable::Shutdown() {
    sqlite3_finalize(name_at_stmt_);
    name_at_stmt_ = nullptr;
    if (get_band_by_id_stmt_) {
        sqlite3_finalize(get_band_by_id_stmt_);
        get_band_by_id_stmt_ = nullptr;
    }
    if (get_band_by_freq_stmt_) {
        sqlite3_finalize(get_band_by_freq_stmt_);
        get_band_by_freq_stmt_ = nullptr;
    }
    if (get_band_up_stmt_) {
        sqlite3_finalize(get_band_up_stmt_);
        get_band_up_stmt_ = nullptr;
    }
    if (get_band_down_stmt_) {
        sqlite3_finalize(get_band_down_stmt_);
        get_band_down_stmt_ = nullptr;
    }
    if (read_all_bands_stmt_) {
        sqlite3_finalize(read_all_bands_stmt_);
        read_all_bands_stmt_ = nullptr;
    }
    get_band_by_id_id_param_index_     = 0;
    get_band_by_freq_freq_param_index_ = 0;
    get_band_up_freq_param_index_      = 0;
    get_band_up_id_param_index_        = 0;
    get_band_down_freq_param_index_    = 0;
    get_band_down_id_param_index_      = 0;
    {
        std::lock_guard<std::mutex> cache_lock(last_band_mutex_);
        last_band = BandInfo{};
        last_band_has_freq = false;
    }
    db_ = nullptr;
}

BandInfoLoadResult BandsTable::get_by_id(int32_t band_id) {
    if (band_id == BAND_UNDEFINED) {
        return {BandInfo{}, NOT_FOUND};
    }

    // Fast path: serve from cache without touching the DB.
    {
        std::lock_guard<std::mutex> cache_lock(last_band_mutex_);
        if (last_band.id == band_id) {
            return {last_band, SUCCESS};
        }
    }

    LV_LOG_USER("Loading band info for id: %i", band_id);

    int            rc;
    StmtResetGuard guard(get_band_by_id_mutex_, get_band_by_id_stmt_);

    rc = sqlite3_bind_int(get_band_by_id_stmt_, get_band_by_id_id_param_index_, band_id);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed to bind bands_id %i: %s", band_id, sqlite3_errmsg(db_));
        return {BandInfo{}, rc};
    }
    rc = sqlite3_step(get_band_by_id_stmt_);
    if (rc == SQLITE_ROW) {
        BandInfo info;
        info.id                  = band_id;
        const unsigned char *txt = sqlite3_column_text(get_band_by_id_stmt_, 0);
        info.name                = txt ? reinterpret_cast<const char *>(txt) : "";
        info.start_freq          = sqlite3_column_int(get_band_by_id_stmt_, 1);
        info.stop_freq           = sqlite3_column_int(get_band_by_id_stmt_, 2);
        info.type                = static_cast<band_type_t>(sqlite3_column_int(get_band_by_id_stmt_, 3));
        {
            std::lock_guard<std::mutex> cache_lock(last_band_mutex_);
            last_band = info;
            last_band_has_freq = false;
        }
        return {info, SUCCESS};
    }
    LV_LOG_USER("No info for band with id: %i", band_id);
    return {BandInfo{}, NOT_FOUND};
}

BandInfoLoadResult BandsTable::get_by_freq(uint32_t freq) {
    {
        std::lock_guard<std::mutex> cache_lock(last_band_mutex_);
        if (last_band_has_freq && freq == last_band_freq) {
            return {last_band, SUCCESS};
        }
    }

    LV_LOG_TRACE("Loading band info for freq: %u", freq);
    int            rc;
    StmtResetGuard guard(get_band_by_freq_mutex_, get_band_by_freq_stmt_);
    rc = sqlite3_bind_int(get_band_by_freq_stmt_, get_band_by_freq_freq_param_index_, freq);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed to bind freq %u: %s", freq, sqlite3_errmsg(db_));
        return {BandInfo{}, rc};
    }
    rc = sqlite3_step(get_band_by_freq_stmt_);
    if (rc == SQLITE_ROW) {
        BandInfo info;
        if (sqlite3_column_type(get_band_by_freq_stmt_, 0) != SQLITE_NULL) {
            // Found an active band
            info.id                  = sqlite3_column_int(get_band_by_freq_stmt_, 0);
            const unsigned char *txt = sqlite3_column_text(get_band_by_freq_stmt_, 1);
            info.name                = txt ? reinterpret_cast<const char *>(txt) : "";
            info.type                = sqlite3_column_int(get_band_by_freq_stmt_, 4) == BAND_ACTIVE ? BAND_ACTIVE : BAND_INACTIVE;
        } else {
            // Found a gap between bands
            info.id   = BAND_UNDEFINED;
            info.type = BAND_INACTIVE;
        }
        info.start_freq = sqlite3_column_int(get_band_by_freq_stmt_, 2);
        if (sqlite3_column_type(get_band_by_freq_stmt_, 3) == SQLITE_NULL) {
            info.stop_freq = 0xFFFFFFFFU;
        } else {
            info.stop_freq = sqlite3_column_int(get_band_by_freq_stmt_, 3);
        }
        {
            std::lock_guard<std::mutex> cache_lock(last_band_mutex_);
            last_band = info;
            last_band_freq = freq;
            last_band_has_freq = true;
        }
        return {info, SUCCESS};
    }
    LV_LOG_WARN("No band info for freq: %u", freq);
    return {BandInfo{}, NOT_FOUND};
}

/* The band list's rows whose defaults differ by IARU region (sql/params.sql has Region 1's): 80 m to 4 MHz and 40 m
 * phone to 7.3 in Region 2 (and the US), 80 m to 3.9 in Region 3, 160 m from 1.8 and 6 m to 54 MHz outside Region 1.
 * Without it 7.2-7.3 and 3.9-4.0 MHz were "Broadcast 41m" and "Broadcast 75m" for a Region 2 radio, in AM */
static const struct {
    int32_t     id;
    const char *name;
    uint32_t    edges[3][2];    /* Regions 1, 2, 3 */
} region_bands[] = {
    {1, "160m", {{1810000, 2000000}, {1800000, 2000000}, {1800000, 2000000}}},
    {2, "80m", {{3500000, 3800000}, {3500000, 4000000}, {3500000, 3900000}}},
    {4, "40m SSB", {{7040000, 7200000}, {7040000, 7300000}, {7040000, 7200000}}},
    {12, "6m", {{50000000, 53900000}, {50000000, 54000000}, {50000000, 54000000}}},
};

/* Only a row with its id, name and edges as from has them changes: one edited on the web page stays as it is. So
 * does one whose new edges would overlap another band of the list but an inactive broadcast band (as the web page's
 * check has it): a band of your own at 3.8-3.9 MHz keeps 80m at 3.8 */
int BandsTable::follow_region(int from, int to) {
    sqlite3_stmt *stmt;
    int           changed = 0;

    if (from < 1 || from > 3 || to < 1 || to > 3 || from == to || !db_) return 0;
    if (sqlite3_prepare_v2(db_,
                           "UPDATE bands SET start_freq = ?1, stop_freq = ?2 "
                           "WHERE id = ?3 AND name = ?4 AND start_freq = ?5 AND stop_freq = ?6 AND NOT EXISTS "
                           "(SELECT 1 FROM bands AS o WHERE o.id != ?3 AND o.start_freq < ?2 AND o.stop_freq > ?1 "
                           "AND NOT (o.id BETWEEN 100 AND 199 AND o.type = 0))",
                           -1, &stmt, 0) != SQLITE_OK) {
        LV_LOG_ERROR("Failed prepare follow_region statement: %s", sqlite3_errmsg(db_));
        return 0;
    }
    for (const auto &b : region_bands) {
        sqlite3_bind_int(stmt, 1, b.edges[to - 1][0]);
        sqlite3_bind_int(stmt, 2, b.edges[to - 1][1]);
        sqlite3_bind_int(stmt, 3, b.id);
        sqlite3_bind_text(stmt, 4, b.name, -1, SQLITE_STATIC);
        sqlite3_bind_int(stmt, 5, b.edges[from - 1][0]);
        sqlite3_bind_int(stmt, 6, b.edges[from - 1][1]);
        if (sqlite3_step(stmt) == SQLITE_DONE) {
            changed += sqlite3_changes(db_);
        } else {
            LV_LOG_ERROR("Band %s not moved to Region %d: %s", b.name, to, sqlite3_errmsg(db_));
        }
        sqlite3_reset(stmt);
    }
    sqlite3_finalize(stmt);
    if (changed) {
        /* the band last looked up may have other edges now: 7.25 MHz is 40m SSB, no more Broadcast 41m */
        std::lock_guard<std::mutex> cache_lock(last_band_mutex_);
        last_band = BandInfo{BAND_UNDEFINED, "", 1, 0, BAND_INACTIVE};
        last_band_has_freq = false;
    }
    LV_LOG_USER("Band list from Region %d to Region %d: %d rows", from, to, changed);
    return changed;
}

BandInfoLoadResult BandsTable::next(int32_t cur_band_id, uint32_t cur_freq, bool up) {
    int           rc;
    sqlite3_stmt *stmt;
    std::mutex   *mux;
    int           freq_idx, band_idx;
    if (up) {
        stmt     = get_band_up_stmt_;
        mux      = &get_band_up_mutex_;
        freq_idx = get_band_up_freq_param_index_;
        band_idx = get_band_up_id_param_index_;
    } else {
        stmt     = get_band_down_stmt_;
        mux      = &get_band_down_mutex_;
        freq_idx = get_band_down_freq_param_index_;
        band_idx = get_band_down_id_param_index_;
    }

    StmtResetGuard guard(*mux, stmt);

    rc = sqlite3_bind_int(stmt, freq_idx, cur_freq);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed to bind freq %u to find up/down stmt: %s", cur_freq, sqlite3_errmsg(db_));
        return {BandInfo{}, rc};
    }
    rc = sqlite3_bind_int(stmt, band_idx, cur_band_id);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed to current band id %i to find up/down stmt: %s", cur_band_id, sqlite3_errmsg(db_));
        return {BandInfo{}, rc};
    }
    rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
        BandInfo info;
        info.id                  = sqlite3_column_int(stmt, 0);
        const unsigned char *txt = sqlite3_column_text(stmt, 1);
        info.name                = txt ? reinterpret_cast<const char *>(txt) : "";
        info.type                = BAND_ACTIVE;
        info.start_freq          = sqlite3_column_int(stmt, 2);
        info.stop_freq           = sqlite3_column_int(stmt, 3);
        {
            std::lock_guard<std::mutex> cache_lock(last_band_mutex_);
            last_band = info;
            last_band_has_freq = false;
        }
        return {info, SUCCESS};
    }
    LV_LOG_INFO("No next band info for freq: %u, cur_id: %i and direction: %i", cur_freq, cur_band_id, up);
    return {BandInfo{}, NOT_FOUND};
}

std::string BandsTable::name_at(int32_t freq) {
    StmtResetGuard guard(name_at_mutex_, name_at_stmt_);
    if (sqlite3_bind_int(name_at_stmt_, 1, freq) != SQLITE_OK || sqlite3_step(name_at_stmt_) != SQLITE_ROW)
        return {};
    const unsigned char *name = sqlite3_column_text(name_at_stmt_, 0);
    return name ? reinterpret_cast<const char *>(name) : "";
}

std::vector<BandInfo> BandsTable::all_bands() {
    int                   rc;
    StmtResetGuard        guard(read_all_bands_mutex_, read_all_bands_stmt_);
    std::vector<BandInfo> result;
    while (1) {
        rc = sqlite3_step(read_all_bands_stmt_);

        if (rc == SQLITE_ROW) {
            BandInfo info;
            info.id                  = sqlite3_column_int(read_all_bands_stmt_, 0);
            const unsigned char *txt = sqlite3_column_text(read_all_bands_stmt_, 1);
            info.name                = txt ? reinterpret_cast<const char *>(txt) : "";
            info.start_freq          = sqlite3_column_int(read_all_bands_stmt_, 2);
            info.stop_freq           = sqlite3_column_int(read_all_bands_stmt_, 3);
            info.type                = static_cast<band_type_t>(sqlite3_column_int(read_all_bands_stmt_, 4));
            result.push_back(info);
        } else if (rc == SQLITE_DONE) {
            break;
        } else {
            LV_LOG_ERROR("Error while reading bands rows: %s", sqlite3_errmsg(db_));
            break;
        }
    }
    return result;
}

// ---------------------------------------------------------------------------
// BandParamsTable
// ---------------------------------------------------------------------------

bool BandParamsTable::Init(sqlite3 *database) {
    if (db_) {
        LV_LOG_ERROR("Repeated BandParamsTable initialization");
        return false;
    }
    db_ = database;

    int rc;

    rc = sqlite3_prepare_v2(db_, "SELECT val FROM band_params WHERE bands_id = :id AND name = :name", -1, &load_stmt_,
                            0);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed prepare BandParamsTable::load: %s", sqlite3_errmsg(db_));
        db_ = nullptr;
        return false;
    }
    load_id_param_index_   = sqlite3_bind_parameter_index(load_stmt_, ":id");
    load_name_param_index_ = sqlite3_bind_parameter_index(load_stmt_, ":name");

    rc = sqlite3_prepare_v2(db_, "INSERT OR REPLACE INTO band_params(bands_id, name, val) VALUES(:id, :name, :val)", -1,
                            &save_stmt_, 0);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed prepare BandParamsTable::save: %s", sqlite3_errmsg(db_));
        sqlite3_finalize(load_stmt_);
        load_stmt_             = nullptr;
        load_id_param_index_   = 0;
        load_name_param_index_ = 0;
        db_                    = nullptr;
        return false;
    }
    save_id_param_index_   = sqlite3_bind_parameter_index(save_stmt_, ":id");
    save_name_param_index_ = sqlite3_bind_parameter_index(save_stmt_, ":name");
    save_val_param_index_  = sqlite3_bind_parameter_index(save_stmt_, ":val");
    return true;
}

void BandParamsTable::Shutdown() {
    if (load_stmt_) {
        sqlite3_finalize(load_stmt_);
        load_stmt_ = nullptr;
    }
    if (save_stmt_) {
        sqlite3_finalize(save_stmt_);
        save_stmt_ = nullptr;
    }
    load_id_param_index_   = 0;
    load_name_param_index_ = 0;
    save_id_param_index_   = 0;
    save_name_param_index_ = 0;
    save_val_param_index_  = 0;
    db_                    = nullptr;
}

std::vector<std::pair<std::string, int32_t>> BandParamsTable::all_int(const char *name) {
    std::vector<std::pair<std::string, int32_t>> result;
    sqlite3_stmt                                *stmt = nullptr;

    if (!db_ || sqlite3_prepare_v2(db_,
                                   "SELECT bands.name, band_params.val FROM band_params "
                                   "JOIN bands ON bands.id = band_params.bands_id "
                                   "WHERE band_params.name = ? ORDER BY bands.start_freq",
                                   -1, &stmt, 0) != SQLITE_OK) {
        return result;
    }
    sqlite3_bind_text(stmt, 1, name, -1, SQLITE_STATIC);
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const unsigned char *txt = sqlite3_column_text(stmt, 0);
        result.emplace_back(txt ? reinterpret_cast<const char *>(txt) : "", sqlite3_column_int(stmt, 1));
    }
    sqlite3_finalize(stmt);
    return result;
}

bool BandParamsTable::key_rows(KeyRows &rows, const char *memory) {
    sqlite3_stmt *stmt = nullptr;
    rows.clear();
    if (!db_ || sqlite3_prepare_v2(db_,
            "SELECT p.bands_id, p.name, p.val FROM band_params p JOIN bands b ON b.id = p.bands_id "
            "WHERE p.name IN ('band_group','split','tx_shift', ?1)",
            -1, &stmt, nullptr) != SQLITE_OK)
        return false;

    int rc = memory ? sqlite3_bind_text(stmt, 1, memory, -1, SQLITE_TRANSIENT) : SQLITE_OK;
    if (rc == SQLITE_OK) {
        while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
            auto &row = rows[sqlite3_column_int(stmt, 0)];
            const char *name = reinterpret_cast<const char *>(sqlite3_column_text(stmt, 1));
            if (name && !strcmp(name, "band_group")) {
                const char *text = reinterpret_cast<const char *>(sqlite3_column_text(stmt, 2));
                if (text) row.group.assign(text, sqlite3_column_bytes(stmt, 2));
            } else if (name && !strcmp(name, "split")) {
                row.split = sqlite3_column_int(stmt, 2) != 0;
            } else if (name && !strcmp(name, "tx_shift")) {
                row.shift = sqlite3_column_int(stmt, 2);
            } else if (sqlite3_column_type(stmt, 2) == SQLITE_INTEGER) {
                const auto hz = sqlite3_column_int64(stmt, 2);
                if (hz > 0 && hz <= INT32_MAX) row.hz = static_cast<int32_t>(hz);
            }
        }
    }
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
}

bool BandParamsTable::Remove(int32_t band_id, const char *name) {
    sqlite3_stmt *stmt = nullptr;

    if (!db_ || sqlite3_prepare_v2(db_, "DELETE FROM band_params WHERE bands_id = ? AND name = ?", -1, &stmt, 0) !=
                    SQLITE_OK) {
        return false;
    }
    sqlite3_bind_int(stmt, 1, band_id);
    sqlite3_bind_text(stmt, 2, name, -1, SQLITE_STATIC);
    bool ok = sqlite3_step(stmt) == SQLITE_DONE;
    sqlite3_finalize(stmt);
    return ok;
}

// ---------------------------------------------------------------------------
// ModeParamsTable
// ---------------------------------------------------------------------------

bool ModeParamsTable::Init(sqlite3 *database) {
    if (db_) {
        LV_LOG_ERROR("Repeated ModeParamsTable initialization");
        return false;
    }
    db_ = database;

    int rc;

    rc = sqlite3_prepare_v2(db_, "SELECT val FROM mode_params WHERE mode = :id AND name = :name", -1, &load_stmt_, 0);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed prepare ModeParamsTable::load: %s", sqlite3_errmsg(db_));
        db_ = nullptr;
        return false;
    }
    load_id_param_index_   = sqlite3_bind_parameter_index(load_stmt_, ":id");
    load_name_param_index_ = sqlite3_bind_parameter_index(load_stmt_, ":name");

    rc = sqlite3_prepare_v2(db_, "INSERT OR REPLACE INTO mode_params(mode, name, val) VALUES(:id, :name, :val)", -1,
                            &save_stmt_, 0);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed prepare ModeParamsTable::save: %s", sqlite3_errmsg(db_));
        sqlite3_finalize(load_stmt_);
        load_stmt_             = nullptr;
        load_id_param_index_   = 0;
        load_name_param_index_ = 0;
        db_                    = nullptr;
        return false;
    }
    save_id_param_index_   = sqlite3_bind_parameter_index(save_stmt_, ":id");
    save_name_param_index_ = sqlite3_bind_parameter_index(save_stmt_, ":name");
    save_val_param_index_  = sqlite3_bind_parameter_index(save_stmt_, ":val");
    return true;
}

void ModeParamsTable::Shutdown() {
    if (load_stmt_) {
        sqlite3_finalize(load_stmt_);
        load_stmt_ = nullptr;
    }
    if (save_stmt_) {
        sqlite3_finalize(save_stmt_);
        save_stmt_ = nullptr;
    }
    load_id_param_index_   = 0;
    load_name_param_index_ = 0;
    save_id_param_index_   = 0;
    save_name_param_index_ = 0;
    save_val_param_index_  = 0;
    db_                    = nullptr;
}

// ---------------------------------------------------------------------------
// TransverterTable
// ---------------------------------------------------------------------------

bool TransverterTable::Init(sqlite3 *database) {
    if (db_) {
        LV_LOG_ERROR("Repeated TransverterTable initialization");
        return false;
    }
    db_ = database;

    int rc;

    rc = sqlite3_prepare_v2(db_, "SELECT val FROM transverter WHERE name = :name AND id = :id", -1, &load_stmt_, 0);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed prepare TransverterTable::load: %s", sqlite3_errmsg(db_));
        db_ = nullptr;
        return false;
    }
    load_name_param_index_ = sqlite3_bind_parameter_index(load_stmt_, ":name");
    load_id_param_index_   = sqlite3_bind_parameter_index(load_stmt_, ":id");

    rc = sqlite3_prepare_v2(db_, "INSERT OR REPLACE INTO transverter(id, name, val) VALUES(:id, :name, :val)", -1,
                            &save_stmt_, 0);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed prepare TransverterTable::save: %s", sqlite3_errmsg(db_));
        sqlite3_finalize(load_stmt_);
        load_stmt_             = nullptr;
        load_name_param_index_ = 0;
        load_id_param_index_   = 0;
        db_                    = nullptr;
        return false;
    }
    save_id_param_index_   = sqlite3_bind_parameter_index(save_stmt_, ":id");
    save_name_param_index_ = sqlite3_bind_parameter_index(save_stmt_, ":name");
    save_val_param_index_  = sqlite3_bind_parameter_index(save_stmt_, ":val");
    return true;
}

void TransverterTable::Shutdown() {
    if (load_stmt_) {
        sqlite3_finalize(load_stmt_);
        load_stmt_ = nullptr;
    }
    if (save_stmt_) {
        sqlite3_finalize(save_stmt_);
        save_stmt_ = nullptr;
    }
    load_id_param_index_   = 0;
    load_name_param_index_ = 0;
    save_id_param_index_   = 0;
    save_name_param_index_ = 0;
    save_val_param_index_  = 0;
    db_                    = nullptr;
}

// ---------------------------------------------------------------------------
// MemoryTable
// ---------------------------------------------------------------------------

bool MemoryTable::Init(sqlite3 *database) {
    if (db_) {
        LV_LOG_ERROR("Repeated MemoryTable initialization");
        return false;
    }
    db_ = database;

    int rc;

    rc = sqlite3_prepare_v2(db_, "SELECT name, val FROM memory WHERE id = :id", -1, &load_stmt_, 0);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed prepare MemoryTable::load: %s", sqlite3_errmsg(db_));
        db_ = nullptr;
        return false;
    }
    load_id_param_index_ = sqlite3_bind_parameter_index(load_stmt_, ":id");

    rc = sqlite3_prepare_v2(db_, "INSERT OR REPLACE INTO memory(id, name, val) VALUES(:id, :name, :val)", -1,
                            &save_stmt_, 0);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed prepare MemoryTable::save: %s", sqlite3_errmsg(db_));
        sqlite3_finalize(load_stmt_);
        load_stmt_           = nullptr;
        load_id_param_index_ = 0;
        db_                  = nullptr;
        return false;
    }
    save_id_param_index_   = sqlite3_bind_parameter_index(save_stmt_, ":id");
    save_name_param_index_ = sqlite3_bind_parameter_index(save_stmt_, ":name");
    save_val_param_index_  = sqlite3_bind_parameter_index(save_stmt_, ":val");
    return true;
}

void MemoryTable::Shutdown() {
    if (load_stmt_) {
        sqlite3_finalize(load_stmt_);
        load_stmt_ = nullptr;
    }
    if (save_stmt_) {
        sqlite3_finalize(save_stmt_);
        save_stmt_ = nullptr;
    }
    load_id_param_index_   = 0;
    save_id_param_index_   = 0;
    save_name_param_index_ = 0;
    save_val_param_index_  = 0;
    db_                    = nullptr;
}

int MemoryTable::Save(int32_t id, const char *name, int32_t value) {
    int            rc;
    StmtResetGuard guard(save_mutex_, save_stmt_);

    rc = sqlite3_bind_int(save_stmt_, save_id_param_index_, id);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed to bind mem id %i: %s", id, sqlite3_errmsg(db_));
        return rc;
    }
    rc = sqlite3_bind_text(save_stmt_, save_name_param_index_, name, strlen(name), 0);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed to bind mem name %s: %s", name, sqlite3_errmsg(db_));
        return rc;
    }
    rc = sqlite3_bind_int(save_stmt_, save_val_param_index_, value);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed to bind mem val %i: %s", value, sqlite3_errmsg(db_));
        return rc;
    }
    rc = sqlite3_step(save_stmt_);
    if (rc != SQLITE_DONE) {
        LV_LOG_ERROR("Failed save memory item %s: %s", name, sqlite3_errmsg(db_));
        return rc;
    }
    return SUCCESS;
}

bool MemoryTable::Load(int32_t id, int32_t &freq, bool &has_freq, int32_t &mode, bool &has_mode, int32_t &agc,
                       bool &has_agc, int32_t &att, bool &has_att, int32_t &pre, bool &has_pre) {
    freq     = 0;
    mode     = 0;
    agc      = 0;
    att      = 0;
    pre      = 0;
    has_freq = false;
    has_mode = false;
    has_agc  = false;
    has_att  = false;
    has_pre  = false;

    int            rc;
    StmtResetGuard guard(load_mutex_, load_stmt_);

    rc = sqlite3_bind_int(load_stmt_, load_id_param_index_, id);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed to bind mem id %i: %s", id, sqlite3_errmsg(db_));
        return false;
    }
    while (1) {
        rc = sqlite3_step(load_stmt_);
        if (rc == SQLITE_ROW) {
            const unsigned char *name_txt = sqlite3_column_text(load_stmt_, 0);
            const char          *name     = name_txt ? reinterpret_cast<const char *>(name_txt) : "";
            const int32_t        val      = sqlite3_column_int(load_stmt_, 1);
            if (strcmp(name, "vfoa_freq") == 0) {
                freq     = val;
                has_freq = true;
            } else if (strcmp(name, "vfoa_mode") == 0) {
                mode     = val;
                has_mode = true;
            } else if (strcmp(name, "vfoa_agc") == 0) {
                agc     = val;
                has_agc = true;
            } else if (strcmp(name, "vfoa_att") == 0) {
                att     = val;
                has_att = true;
            } else if (strcmp(name, "vfoa_pre") == 0) {
                pre     = val;
                has_pre = true;
            }
        } else if (rc == SQLITE_DONE) {
            break;
        } else {
            LV_LOG_ERROR("Error while reading memory rows: %s", sqlite3_errmsg(db_));
            return false;
        }
    }
    return has_freq;
}

// ---------------------------------------------------------------------------
// DigitalModesTable
// ---------------------------------------------------------------------------

bool DigitalModesTable::Init(sqlite3 *database) {
    if (db_) {
        LV_LOG_ERROR("Repeated DigitalModesTable initialization");
        return false;
    }
    db_ = database;

    int rc;

    rc = sqlite3_prepare_v2(
        db_,
        "SELECT label, freq, mode FROM digital_modes WHERE type = :type AND freq > :freq ORDER BY freq ASC LIMIT 1", -1,
        &get_next_stmt_, 0);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed prepare DigitalModesTable::get_next: %s", sqlite3_errmsg(db_));
        db_ = nullptr;
        return false;
    }
    get_next_type_param_index_ = sqlite3_bind_parameter_index(get_next_stmt_, ":type");
    get_next_freq_param_index_ = sqlite3_bind_parameter_index(get_next_stmt_, ":freq");

    rc = sqlite3_prepare_v2(
        db_, "SELECT label, freq, mode FROM digital_modes WHERE type = :type ORDER BY ABS(freq - :freq) ASC LIMIT 1",
        -1, &get_closest_stmt_, 0);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed prepare DigitalModesTable::get_closest: %s", sqlite3_errmsg(db_));
        sqlite3_finalize(get_next_stmt_);
        get_next_stmt_             = nullptr;
        get_next_type_param_index_ = 0;
        get_next_freq_param_index_ = 0;
        db_                        = nullptr;
        return false;
    }
    get_closest_type_param_index_ = sqlite3_bind_parameter_index(get_closest_stmt_, ":type");
    get_closest_freq_param_index_ = sqlite3_bind_parameter_index(get_closest_stmt_, ":freq");

    rc = sqlite3_prepare_v2(
        db_,
        "SELECT label, freq, mode FROM digital_modes WHERE type = :type AND freq < :freq ORDER BY freq DESC LIMIT 1",
        -1, &get_prev_stmt_, 0);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed prepare DigitalModesTable::get_prev: %s", sqlite3_errmsg(db_));
        sqlite3_finalize(get_next_stmt_);
        sqlite3_finalize(get_closest_stmt_);
        get_next_stmt_                = nullptr;
        get_closest_stmt_             = nullptr;
        get_next_type_param_index_    = 0;
        get_next_freq_param_index_    = 0;
        get_closest_type_param_index_ = 0;
        get_closest_freq_param_index_ = 0;
        db_                           = nullptr;
        return false;
    }
    get_prev_type_param_index_ = sqlite3_bind_parameter_index(get_prev_stmt_, ":type");
    get_prev_freq_param_index_ = sqlite3_bind_parameter_index(get_prev_stmt_, ":freq");
    return true;
}

void DigitalModesTable::Shutdown() {
    if (get_next_stmt_) {
        sqlite3_finalize(get_next_stmt_);
        get_next_stmt_ = nullptr;
    }
    if (get_closest_stmt_) {
        sqlite3_finalize(get_closest_stmt_);
        get_closest_stmt_ = nullptr;
    }
    if (get_prev_stmt_) {
        sqlite3_finalize(get_prev_stmt_);
        get_prev_stmt_ = nullptr;
    }
    get_next_type_param_index_    = 0;
    get_next_freq_param_index_    = 0;
    get_closest_type_param_index_ = 0;
    get_closest_freq_param_index_ = 0;
    get_prev_type_param_index_    = 0;
    get_prev_freq_param_index_    = 0;
    db_                           = nullptr;
}

DigitalModesTable::LoadResult DigitalModesTable::find_next(int32_t type, int32_t current_freq) {
    int            rc;
    StmtResetGuard guard(get_next_mutex_, get_next_stmt_);

    rc = sqlite3_bind_int(get_next_stmt_, get_next_type_param_index_, type);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed to bind digital type %i to find_next stmt: %s", type, sqlite3_errmsg(db_));
        return {Record{}, rc};
    }
    rc = sqlite3_bind_int(get_next_stmt_, get_next_freq_param_index_, current_freq);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed to bind digital freq %i to find_next stmt: %s", current_freq, sqlite3_errmsg(db_));
        return {Record{}, rc};
    }
    rc = sqlite3_step(get_next_stmt_);
    if (rc == SQLITE_ROW) {
        Record               record;
        const unsigned char *txt = sqlite3_column_text(get_next_stmt_, 0);
        record.label             = txt ? reinterpret_cast<const char *>(txt) : "";
        record.freq              = sqlite3_column_int(get_next_stmt_, 1);
        record.mode              = sqlite3_column_int(get_next_stmt_, 2);
        // record.label is copied into a std::string: sqlite3_reset (run by the
        // guard on scope exit) invalidates the column text pointer.
        return {record, SUCCESS};
    }
    if (rc == SQLITE_DONE) {
        /* The end of the list, where cfg_digital_list() stops every time: the keyboard modes read it at each band key,
         * and their type mostly has no row at all */
        LV_LOG_INFO("No next digital mode for type=%i, freq=%i", type, current_freq);
        return {Record{}, NOT_FOUND};
    }
    LV_LOG_WARN("find_next failed: %s", sqlite3_errmsg(db_));
    return {Record{}, rc};
}

DigitalModesTable::LoadResult DigitalModesTable::find_closest(int32_t type, int32_t current_freq) {
    int            rc;
    StmtResetGuard guard(get_closest_mutex_, get_closest_stmt_);

    rc = sqlite3_bind_int(get_closest_stmt_, get_closest_type_param_index_, type);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed to bind digital type %i to find_closest stmt: %s", type, sqlite3_errmsg(db_));
        return {Record{}, rc};
    }
    rc = sqlite3_bind_int(get_closest_stmt_, get_closest_freq_param_index_, current_freq);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed to bind digital freq %i to find_closest stmt: %s", current_freq, sqlite3_errmsg(db_));
        return {Record{}, rc};
    }
    rc = sqlite3_step(get_closest_stmt_);
    if (rc == SQLITE_ROW) {
        Record               record;
        const unsigned char *txt = sqlite3_column_text(get_closest_stmt_, 0);
        record.label             = txt ? reinterpret_cast<const char *>(txt) : "";
        record.freq              = sqlite3_column_int(get_closest_stmt_, 1);
        record.mode              = sqlite3_column_int(get_closest_stmt_, 2);
        return {record, SUCCESS};
    }
    if (rc == SQLITE_DONE) {
        LV_LOG_WARN("No closest digital mode for type=%i, freq=%i", type, current_freq);
        return {Record{}, NOT_FOUND};
    }
    LV_LOG_WARN("find_closest failed: %s", sqlite3_errmsg(db_));
    return {Record{}, rc};
}

DigitalModesTable::LoadResult DigitalModesTable::find_prev(int32_t type, int32_t current_freq) {
    int            rc;
    StmtResetGuard guard(get_prev_mutex_, get_prev_stmt_);

    rc = sqlite3_bind_int(get_prev_stmt_, get_prev_type_param_index_, type);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed to bind digital type %i to find_prev stmt: %s", type, sqlite3_errmsg(db_));
        return {Record{}, rc};
    }
    rc = sqlite3_bind_int(get_prev_stmt_, get_prev_freq_param_index_, current_freq);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed to bind digital freq %i to find_prev stmt: %s", current_freq, sqlite3_errmsg(db_));
        return {Record{}, rc};
    }
    rc = sqlite3_step(get_prev_stmt_);
    if (rc == SQLITE_ROW) {
        Record               record;
        const unsigned char *txt = sqlite3_column_text(get_prev_stmt_, 0);
        record.label             = txt ? reinterpret_cast<const char *>(txt) : "";
        record.freq              = sqlite3_column_int(get_prev_stmt_, 1);
        record.mode              = sqlite3_column_int(get_prev_stmt_, 2);
        return {record, SUCCESS};
    }
    if (rc == SQLITE_DONE) {
        LV_LOG_WARN("No prev digital mode for type=%i, freq=%i", type, current_freq);
        return {Record{}, NOT_FOUND};
    }
    LV_LOG_WARN("find_prev failed: %s", sqlite3_errmsg(db_));
    return {Record{}, rc};
}

// ---------------------------------------------------------------------------
// AtuTable
// ---------------------------------------------------------------------------

bool AtuTable::Init(sqlite3 *database) {
    if (db_) {
        LV_LOG_ERROR("Repeated AtuTable initialization");
        return false;
    }
    db_ = database;

    int rc;

    rc = sqlite3_prepare_v2(db_, "INSERT OR REPLACE INTO atu(ant, freq, val) VALUES(:ant, :freq, :val)", -1,
                            &save_stmt_, 0);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed prepare AtuTable::save: %s", sqlite3_errmsg(db_));
        db_ = nullptr;
        return false;
    }
    save_ant_param_index_  = sqlite3_bind_parameter_index(save_stmt_, ":ant");
    save_freq_param_index_ = sqlite3_bind_parameter_index(save_stmt_, ":freq");
    save_val_param_index_  = sqlite3_bind_parameter_index(save_stmt_, ":val");

    rc = sqlite3_prepare_v2(
        db_, "DELETE FROM atu WHERE ant = :ant AND (freq BETWEEN :freq - :step AND :freq + :step) AND (:freq != freq)",
        -1, &delete_adjacent_stmt_, 0);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed prepare AtuTable::delete_adjacent: %s", sqlite3_errmsg(db_));
        sqlite3_finalize(save_stmt_);
        save_stmt_             = nullptr;
        save_ant_param_index_  = 0;
        save_freq_param_index_ = 0;
        save_val_param_index_  = 0;
        db_                    = nullptr;
        return false;
    }
    delete_adjacent_ant_param_index_  = sqlite3_bind_parameter_index(delete_adjacent_stmt_, ":ant");
    delete_adjacent_freq_param_index_ = sqlite3_bind_parameter_index(delete_adjacent_stmt_, ":freq");
    delete_adjacent_step_param_index_ = sqlite3_bind_parameter_index(delete_adjacent_stmt_, ":step");

    rc =
        sqlite3_prepare_v2(db_, "SELECT freq, val FROM atu WHERE ant = :ant ORDER BY freq ASC", -1, &load_all_stmt_, 0);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed prepare AtuTable::load_all: %s", sqlite3_errmsg(db_));
        sqlite3_finalize(save_stmt_);
        sqlite3_finalize(delete_adjacent_stmt_);
        save_stmt_                        = nullptr;
        delete_adjacent_stmt_             = nullptr;
        save_ant_param_index_             = 0;
        save_freq_param_index_            = 0;
        save_val_param_index_             = 0;
        delete_adjacent_ant_param_index_  = 0;
        delete_adjacent_freq_param_index_ = 0;
        delete_adjacent_step_param_index_ = 0;
        db_                               = nullptr;
        return false;
    }
    load_all_ant_param_index_ = sqlite3_bind_parameter_index(load_all_stmt_, ":ant");
    return true;
}

void AtuTable::Shutdown() {
    if (save_stmt_) {
        sqlite3_finalize(save_stmt_);
        save_stmt_ = nullptr;
    }
    if (delete_adjacent_stmt_) {
        sqlite3_finalize(delete_adjacent_stmt_);
        delete_adjacent_stmt_ = nullptr;
    }
    if (load_all_stmt_) {
        sqlite3_finalize(load_all_stmt_);
        load_all_stmt_ = nullptr;
    }
    save_ant_param_index_             = 0;
    save_freq_param_index_            = 0;
    save_val_param_index_             = 0;
    delete_adjacent_ant_param_index_  = 0;
    delete_adjacent_freq_param_index_ = 0;
    delete_adjacent_step_param_index_ = 0;
    load_all_ant_param_index_         = 0;
    db_                               = nullptr;
}

int AtuTable::Save(int32_t ant, int32_t freq, uint32_t network) {
    int            rc;
    StmtResetGuard guard(save_mutex_, save_stmt_);

    rc = sqlite3_bind_int(save_stmt_, save_ant_param_index_, ant);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed to bind atu ant %i: %s", ant, sqlite3_errmsg(db_));
        return rc;
    }
    rc = sqlite3_bind_int(save_stmt_, save_freq_param_index_, freq);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed to bind atu freq %i: %s", freq, sqlite3_errmsg(db_));
        return rc;
    }
    rc = sqlite3_bind_int(save_stmt_, save_val_param_index_, static_cast<int32_t>(network));
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed to bind atu val %u: %s", network, sqlite3_errmsg(db_));
        return rc;
    }
    rc = sqlite3_step(save_stmt_);
    if (rc != SQLITE_DONE) {
        LV_LOG_ERROR("Failed save atu row for ant %i, freq %i: %s", ant, freq, sqlite3_errmsg(db_));
        return rc;
    }
    return SUCCESS;
}

int AtuTable::DeleteAdjacent(int32_t ant, int32_t freq, int32_t step) {
    int            rc;
    StmtResetGuard guard(delete_adjacent_mutex_, delete_adjacent_stmt_);

    rc = sqlite3_bind_int(delete_adjacent_stmt_, delete_adjacent_ant_param_index_, ant);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed to bind atu delete ant %i: %s", ant, sqlite3_errmsg(db_));
        return rc;
    }
    rc = sqlite3_bind_int(delete_adjacent_stmt_, delete_adjacent_freq_param_index_, freq);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed to bind atu delete freq %i: %s", freq, sqlite3_errmsg(db_));
        return rc;
    }
    rc = sqlite3_bind_int(delete_adjacent_stmt_, delete_adjacent_step_param_index_, step);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed to bind atu delete step %i: %s", step, sqlite3_errmsg(db_));
        return rc;
    }
    rc = sqlite3_step(delete_adjacent_stmt_);
    if (rc != SQLITE_DONE) {
        LV_LOG_ERROR("Failed delete adjacent atu rows for ant %i, freq %i: %s", ant, freq, sqlite3_errmsg(db_));
        return rc;
    }
    return SUCCESS;
}

int AtuTable::LoadAll(int32_t ant, std::vector<AtuEntry> &out) {
    int            rc;
    StmtResetGuard guard(load_all_mutex_, load_all_stmt_);

    out.clear();
    rc = sqlite3_bind_int(load_all_stmt_, load_all_ant_param_index_, ant);
    if (rc != SQLITE_OK) {
        LV_LOG_ERROR("Failed to bind atu load ant %i: %s", ant, sqlite3_errmsg(db_));
        return rc;
    }
    while (1) {
        rc = sqlite3_step(load_all_stmt_);
        if (rc == SQLITE_ROW) {
            AtuEntry entry;
            entry.freq    = sqlite3_column_int(load_all_stmt_, 0);
            entry.network = static_cast<uint32_t>(sqlite3_column_int(load_all_stmt_, 1));
            out.push_back(entry);
        } else if (rc == SQLITE_DONE) {
            break;
        } else {
            LV_LOG_ERROR("Error while reading atu rows: %s", sqlite3_errmsg(db_));
            return rc;
        }
    }
    return SUCCESS;
}

// ---------------------------------------------------------------------------
// Global database entry points
// ---------------------------------------------------------------------------

static std::recursive_mutex tx_mutex;
static sqlite3             *shared_db;

extern "C" void cfg_db_tx_lock(void) {
    tx_mutex.lock();
}

extern "C" void cfg_db_tx_unlock(void) {
    tx_mutex.unlock();
}

extern "C" bool cfg_db_in_transaction(void) {
    return shared_db && !sqlite3_get_autocommit(shared_db);
}

/* False when a table's statements cannot be made (a table missing or of another shape): the tables done are shut
 * down again, and params/db.c takes the defaults instead. It used to exit(1), and the GUI stopped at every start */
extern "C" bool cfg_db_init(sqlite3 *database) {
    shared_db = database;
    if (ParamsTable::Init(database) && BandsTable::Init(database) && BandParamsTable::Init(database) &&
        ModeParamsTable::Init(database) && TransverterTable::Init(database) && MemoryTable::Init(database) &&
        DigitalModesTable::Init(database) && AtuTable::Init(database)) {
        return true;
    }
    cfg_db_shutdown();
    shared_db = nullptr;
    return false;
}

void cfg_db_shutdown() {
    ParamsTable::Shutdown();
    BandsTable::Shutdown();
    BandParamsTable::Shutdown();
    ModeParamsTable::Shutdown();
    TransverterTable::Shutdown();
    MemoryTable::Shutdown();
    DigitalModesTable::Shutdown();
    AtuTable::Shutdown();
}
