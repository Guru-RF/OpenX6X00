# Runtime script font metrics

Run `bash tools/script_metrics/run.sh` on Linux with CMake and a native C
compiler. It builds its own headless LVGL library. No radio is needed.

The production cache is tested against tiny_ttf with the bundled Noto CJK CFF
font and Inter TrueType font, at five sizes each. Checks compare exact advances,
bounds, offsets, bit depth and missing/control glyph behavior with varied next
characters (including kerning pairs). More pairs than the cache capacity exercise
collisions and replacement. Real LVGL frames must remain pixel identical with
the original font, a cold cache and a warm cache, including font fallback.
Repeated hits must make zero calls to the original metrics parser. The harness
uses ASan/UBSan; the existing LVGL archive is not itself sanitizer instrumented.

The cache is restricted to runtime script fonts at an immutable em size. It
keeps 1024 exact `(letter, next letter)` results per size, in 256 four-way sets.
Entries and bitmap pointers are not shared between sizes or font files. Only
metrics are cached here; tiny_ttf continues to own and evict all bitmaps. If the
bounded cache allocation fails the original font is used. Script fonts and their
caches have the existing process lifetime, including across theme changes.
