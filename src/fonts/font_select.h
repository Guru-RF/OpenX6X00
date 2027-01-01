#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Saved values and theme IDs. Sony (0) and Arial (3) both select Hack. */
enum { FONT_HACK = 0, FONT_SONY = FONT_HACK, FONT_ROBOTO, FONT_DEJAVU, FONT_ARIAL,
       FONT_RCOND, FONT_PIXEL, FONT_CODEC };   /* CODEC: the Codec theme's (Share Tech Mono) */

/* At boot and on a theme change, before the styles and widgets are made with the fonts */
void fonts_apply(uint8_t choice);
void fonts_scale(int steps);
const struct _lv_font_t *font_down(const struct _lv_font_t *f, int steps);

#ifdef __cplusplus
}
#endif
