# Band lookup regression test

Run `make -C tools/band_cache` from the repository root. This needs a C++17
compiler, SQLite development headers/library and the initialized LVGL submodule.
It uses the real `src/cfg/db.cpp` and `sql/params.sql` with an in-memory database;
no radio hardware or saved settings are accessed.

The checks cover:

- Active-band precedence within Region 2's amateur/broadcast overlaps.
- Shared band edges approached from both directions, including gap endpoints.
- ID lookups and band-key navigation between frequency lookups.
- Higher-priority custom active bands and excluded inactive custom bands.
- Region changes and shutdown/reinitialization invalidating cached results.
- Repeated exact-frequency lookups retaining the database cache.

`LVGL`, `BUILD`, `CPPFLAGS`, `LDFLAGS` and `LDLIBS` can select host dependencies
and an output directory outside the checkout.

The fix caches an exact frequency rather than the last band's entire range.
Each distinct tuning frequency therefore executes the existing lookup query;
repeated lookups of that frequency remain cached. Radio tuning performance
has not been measured by this host test. The per-frequency lookup message is
at trace level to avoid adding a normal log entry for each tuning step.
