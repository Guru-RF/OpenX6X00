# Modes selection frame

Run `bash tools/modes_menu/run.sh` in the existing Linux builder. `SYSROOT`
provides dependency headers. The runner builds native LVGL itself unless
`LVGL_LIB` selects an existing library with the same configuration.

The real Modes menu and LVGL process selection keys in icon and list layouts.
All icons and labels must retain identical bounds while selection moves forward,
backward, up and down, including the first/last item, remembered selection and
missing icons. Pixel checks confirm the selected 2px frame still draws. Icon
layout borders stay at 1px and list layout borders stay at 0px; the selection
frame is painted after children. The frame does not reduce the content area.

Fixtures stub hardware, audio, speech and app startup. They never launch a digital
mode or transmit. PPM previews are written to `build/`.
