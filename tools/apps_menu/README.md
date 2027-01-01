# APP menu selection rendering

Run `bash tools/apps_menu/run.sh` in the existing Linux build environment.
It builds a native headless LVGL library using the repository configuration.
Set `LVGL_LIB` to reuse a compatible static library. `SYSROOT` can override the
Buildroot sysroot path used for the liquid-dsp and ft8_lib headers. A native
C compiler, CMake and Python 3 are required; no radio is needed.

The real `apps_menu.c`, Hack fonts and LVGL renderer run with stand-ins for
radio services and icon assets. Selection is compared pixel for pixel with
a full-grid styling reference using the same fixed content area and overlay.
The layout border stays at 1px; the selected 2px frame is painted over the
children. Icon and text bounds must stay identical across selection changes,
and pixel checks verify the overlay's thickness. Checks cover forward/reverse moves,
row changes, scrolling beyond the visible rows, first/last tiles, hidden apps,
reopening with a remembered selection, and repeated unchanged selections.
The title and description must be vertically centred together for every tile,
including wrapped descriptions and larger font line heights. `build/menu.ppm`
previews the production layout with fixture icons and colours.
Local moves must invalidate only the two affected tiles. Clicks on the voice
tiles must reach the startup stub with the corresponding app action. No app
is launched and no radio or RF device is accessed.

Pointer swipes fully or partly clip the selected first and last tiles. One
encoder step left from the first visible app must select Settings, and one
step right from Settings must select the first visible app, even with Modes
hidden. The selected tile must scroll fully into view, and reversing the
step must restore the original image with focus on the grid.
