/* Host test shim of LVGL: the timers voice_net.c runs on and the one label it shows, its badge (host.c) */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

typedef struct lv_obj_t   lv_obj_t;
typedef struct lv_timer_t lv_timer_t;
typedef struct lv_font_t { int unused; } lv_font_t;
typedef int  lv_color_t;
typedef int  lv_event_code_t;
typedef void (*lv_timer_cb_t)(lv_timer_t *);

enum { LV_KEY_BACKSPACE = 8, LV_KEY_UP = 17, LV_KEY_DOWN = 18 };     /* gui_events.h names its keys after them */

lv_timer_t *lv_timer_create(lv_timer_cb_t cb, uint32_t period, void *user);
void        lv_timer_del(lv_timer_t *t);
void        lv_timer_set_repeat_count(lv_timer_t *t, int32_t n);

#define LV_MIN(a, b)              ((a) < (b) ? (a) : (b))
#define LV_MAX(a, b)              ((a) > (b) ? (a) : (b))
#define LV_CLAMP(lo, v, hi)       LV_MAX(lo, LV_MIN(v, hi))
#define LV_LOG_ERROR(...)         ((void)fprintf(stderr, __VA_ARGS__))

/* The badge: its text and whether it shows */
enum { LV_OPA_COVER = 255, LV_ALIGN_TOP_LEFT = 1, LV_OBJ_FLAG_HIDDEN = 1, LV_OBJ_FLAG_CLICKABLE = 2 };
lv_obj_t   *lv_layer_top(void);
lv_obj_t   *lv_label_create(lv_obj_t *parent);
bool        lv_obj_is_valid(const lv_obj_t *o);
void        lv_label_set_text(lv_obj_t *o, const char *text);
const char *lv_label_get_text(const lv_obj_t *o);
void        lv_obj_add_flag(lv_obj_t *o, int flag);
void        lv_obj_clear_flag(lv_obj_t *o, int flag);
bool        lv_obj_has_flag(const lv_obj_t *o, int flag);
#define lv_obj_set_style_text_font(o, f, s)     ((void)(f))
#define lv_obj_set_style_bg_opa(o, v, s)        ((void)0)
#define lv_obj_set_style_border_width(o, v, s)  ((void)0)
#define lv_obj_set_style_radius(o, v, s)        ((void)0)
#define lv_obj_set_style_pad_hor(o, v, s)       ((void)0)
#define lv_obj_set_style_pad_ver(o, v, s)       ((void)0)
#define lv_obj_align(o, a, x, y)                ((void)0)
#define lv_obj_set_style_bg_color(o, c, s)      ((void)(c))
#define lv_obj_set_style_border_color(o, c, s)  ((void)(c))
#define lv_obj_set_style_text_color(o, c, s)    ((void)(c))
