/* SPDX-License-Identifier: LGPL-2.1-or-later */
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "calling_marks.h"
#include "custom_markers.h"
#include "channel_list.h"

static channel_t channels[CHANNELS_MAX];
static uint16_t channel_count;
uint16_t channels_count(void) { return channel_count; }
const channel_t *channels_get(uint16_t i) { assert(i < channel_count); return &channels[i]; }
const char *channels_display_name(uint16_t i) { return channels_get(i)->name; }

static custom_marker_list_t own_list;
const custom_marker_list_t *custom_markers_current(void) { return &own_list; }
static uint32_t panel;

enum { BOARD_DISP_W=800, SPOT_MARKS_H=44, CLUSTER_MAX_SPOTS=300,
       cfg_call_marks=1, cfg_cluster_spots_wf, cfg_birdie_marks, cfg_custom_marks, cfg_channel_marks,
       TC_spot=1, TC_alert=2, TC_text=3, TC_err=4, TC_panel=5, VISION_FONT_STEPS=1,
       LV_OBJ_FLAG_HIDDEN=1, LV_OPA_COVER=255, LV_OPA_TRANSP=0, LV_TEXT_FLAG_NONE=0 };
typedef int16_t lv_coord_t;
typedef struct { int x, y, h, hide, color; char text[32]; } lv_obj_t;
typedef struct { int x1, y1; } lv_area_t;
typedef int lv_timer_t;
typedef struct { int freq_hz; char dx[16]; } cluster_spot_t;
typedef struct { uint32_t gen; } cluster_filter_t;
static cluster_filter_t flt;
static int settings[6]={0,0,1,1,1};
static int column, use_filter=1, nfilter;
static int sony_22=10;
static struct { int vision,mono; } theme_shape;
static int *font_down(int *f,int step) { (void)step;return f; }
static int param_i_get(int k) {return settings[k];}
#include <stdatomic.h>
#include <pthread.h>
#include "band_plan.h"

static int plan_id, ncur;
static atomic_uint plan_gen;
static pthread_mutex_t cur_lock = PTHREAD_MUTEX_INITIALIZER;
#include "plans.inc"

static void select_plan(int id, bool pacific) {
    plan_id = id;
    ncur = plan_build(id, pacific, cur);
    assert(ncur > 0 && ncur <= LEN(cur));
    atomic_fetch_add(&plan_gen, 1);
}
static int birdie_count(void) {return 1;}
static int birdie_at(int i) {(void)i;return 7090000;}
static bool cluster_column_area(lv_area_t *a) {a->x1=558;a->y1=23;return column;}
static cluster_filter_t *cluster_filter(void) {return &flt;}
static int cluster_client_snapshot(cluster_spot_t *s,int n,uint32_t *g) {
    (void)s;(void)n;(void)g;return -1;
}
static bool cluster_filter_pass(const cluster_filter_t *f,const cluster_spot_t *s,uint16_t t) {
    (void)f;(void)t;assert(s);nfilter++;return use_filter;
}
static int cluster_alert_match(const cluster_filter_t *f,const cluster_spot_t *s) {
    (void)f;assert(s);return 0;
}
#define TC(x) TC_##x
#define theme_hex(x) ((x) == TC_panel ? panel : (uint32_t)(x))
#define lv_color_hex(x) (x)
#define LV_MAX(a,b) ((a)>(b)?(a):(b))
#define lv_obj_add_flag(o,f) ((o)->hide=1)
#define lv_obj_clear_flag(o,f) ((o)->hide=0)
#define lv_obj_set_height(o,v) ((o)->h=(v))
#define lv_obj_set_style_text_color(o,c,p) ((o)->color=(c))
#define lv_obj_set_style_bg_color(o,c,p) ((o)->color=(c))
#define lv_obj_set_style_bg_opa(o,c,p) ((void)0)
static void lv_obj_set_pos(lv_obj_t *o,int x,int y) {o->x=x;o->y=y;}
static void lv_label_set_text(lv_obj_t *o,const char *s) {assert(strlen(s)<sizeof o->text);strcpy(o->text,s);}
static int lv_txt_get_width(const char *t,size_t n,int *f,int b,int flags) {
    (void)b;(void)flags;assert(n==strlen(t));return (int)n * *f;
}
#include "tested.inc"
static mark_t *mark_at(int i) { assert(i < POOL); return &marks[i]; }
static lv_obj_t labels[POOL], ticks[POOL], birds[BIRDIE_POOL];
static void geometry(void) {
    int bound=column?558:WIDTH;
    for(int i=0;i<POOL;i++) {
        lv_obj_t *l=&labels[i];
        if (!ticks[i].hide) assert(ticks[i].x+LINE_W/2>=0 && ticks[i].x+LINE_W/2<WIDTH);
        if (l->hide) continue;
        int w=(int)strlen(l->text)*sony_22+4;
        assert(l->x>=0 && l->x+w<=bound && !ticks[i].hide && ticks[i].h>0);
        for(int k=0;k<i;k++){
            lv_obj_t *p=&labels[k];
            if (p->hide || l->y!=p->y) continue;
            int v=(int)strlen(p->text)*sony_22+4;
            assert(l->x+w+GAP<=p->x || p->x+v+GAP<=l->x);
        }
    }
}
/* Check the display at an exact frequency without triggering a manual refresh.
 * Use a narrow span to expose any stale label when plans change. */
static void see(int hz, const char *label) {
    spot_marks_update(hz, 500);
    timer_cb(NULL);
    assert(!!labels[0].hide == !label && !!ticks[0].hide == !label);
    if (label) assert(!strcmp(labels[0].text, label));
    assert(labels[1].hide && ticks[1].hide);
}

static int check_plan(int plan, bool pacific) {
    select_plan(plan, pacific);
    timer_cb(NULL);
    assert(calling_plan() == plan);
    int total=0, tuned=0, last=0;
    unsigned cursor = 0;
    int32_t web_hz;
    for (int i=0; i<CALLING_MARK_COUNT; i++) {
        const calling_mark_t *ref = &calling_marks[i];
        if (!mark_in_plan(ref,plan)) continue;
        const char *web_label = spot_marks_next_calling(plan, &cursor, &web_hz);
        assert(web_label && web_hz == ref->hz && !strcmp(web_label, ref->label));
        int f=ref->hz;
        assert(f>last);
        last=f;
        total++;
        if (plan >= BP_PLAN_US_EXTRA) {
            assert(region_of(plan)==2);
            int kind=band_plan_type(f);
            assert(kind!=BP_OUT && kind!=BP_BCN && kind>=0);
            if (ref->kind==CM_PHONE) assert(kind==BP_ALL);
            if (ref->kind == CM_DATA && kind != BP_DIG && kind != BP_ALL) {
                assert(kind == BP_CW);
                assert(f == 28180000 || (f == 21140000 && plan != BP_PLAN_US_TECH));
            }
            if (plan==BP_PLAN_US_TECH && f<28000000) assert(ref->kind==CM_CW);
        }
        see(f,ref->label);
        assert(ticks[0].x+LINE_W/2==400 && !shown_n && !spot_marks_crossed(f-1,f+1,&tuned));
        spot_marks_update(f+251,250);assert(ticks[0].hide);
        spot_marks_update(f+500,500);assert(!ticks[0].hide && ticks[0].x+LINE_W/2==0);
        spot_marks_update(f-250,250);assert(ticks[0].hide);
        for(int w=8;w<=14;w+=3)for(int c=0;c<2;c++)for(int j=-4;j<=4;j++){
            sony_22=w;column=c;theme_shape.vision=c;theme_shape.mono=!c;
            spot_marks_update(f+j*12500,50000);
            geometry();
        }
        column=0;sony_22=10;
    }
    assert(!spot_marks_next_calling(plan, &cursor, &web_hz));
    if (plan >= BP_PLAN_US_EXTRA) {
        // Check each class in both location variants, including transitions
        // while the dial stays put. The two FT4 exceptions leave CW intact.
        assert(band_plan_type(21140000) == BP_CW && band_plan_type(28180000) == BP_CW);
        see(21140000, plan == BP_PLAN_US_TECH ? NULL : "21.140 FT4");
        see(28180000, "28.180 FT4");
        see(21074000, plan == BP_PLAN_US_TECH ? NULL : "21.074 FT8");
        see(3575000, plan == BP_PLAN_US_TECH ? NULL : "3.575 FT4");
        see(7047500, plan == BP_PLAN_US_TECH ? NULL : "7.0475 FT4");
    }
    return total;
}

static double linear(unsigned channel) {
    double v = (channel & 255) / 255.0;
    return v <= 0.04045 ? v / 12.92 : pow((v + 0.055) / 1.055, 2.4);
}

static double luminance(uint32_t rgb) {
    return 0.2126 * linear(rgb >> 16) + 0.7152 * linear(rgb >> 8) + 0.0722 * linear(rgb);
}

static void check_custom(void) {
    int32_t tuned = 0;
    column = 0;
    settings[cfg_cluster_spots_wf] = 0;
    settings[cfg_custom_marks] = 1;
    settings[cfg_call_marks] = 0;
    own_list = (custom_marker_list_t){2, {{7090000, "Home", 1, 1}, {7090000, "Away", 2, 2}}};
    select_plan(BP_PLAN_R1, false);
    spot_marks_refresh();
    see(7090000, "Home");
    // Hidden references are still listed on the web page.
    unsigned cursor = 0;
    int32_t hz = 0;
    const char *label;
    while ((label = spot_marks_next_calling(BP_PLAN_R1, &cursor, &hz)) && hz < 7090000) {}
    assert(label && hz == 7090000 && !strcmp(label, "7.090 SSB QRP"));
    assert(labels[0].color == 0x58ed91 && ticks[0].color == 0x58ed91);
    // Outdoor's white outline and its first three weak-signal palette stops.
    panel = 0xffffff;
    const uint32_t bg[] = {0xffffff, 0xfafafa, 0xe6e6e6, 0xc8c8c8};
    for (unsigned i = 0; i < MARKER_COLOURS; ++i) {
        own_list.rows[0].colour = i;
        spot_marks_refresh();
        assert(!labels[0].hide && labels[0].color == ticks[0].color);
        for (unsigned j = 0; j < LEN(bg); ++j)
            assert((luminance(bg[j]) + 0.05) / (luminance(labels[0].color) + 0.05) >= 4.5);
    }
    theme_shape.mono = 1;
    spot_marks_refresh();
    assert(ticks[0].color == TC_spot);
    theme_shape.mono = 0;
    panel = 0;
    spot_marks_refresh();
    assert(labels[0].color == 0xffffff && ticks[0].color == 0xffffff);
    assert(!shown_n && !spot_marks_crossed(7089000, 7090000, &tuned));
    select_plan(BP_PLAN_US_TECH, false);
    see(7090000, "Away");
    select_plan(BP_PLAN_R3, false);
    see(7090000, NULL);
    select_plan(BP_PLAN_R1, false);
    settings[cfg_call_marks] = 1;
    see(7090000, "Home");
    settings[cfg_custom_marks] = 0;
    spot_marks_refresh();
    see(7090000, "7.090 SSB QRP");
    settings[cfg_call_marks] = 0;
    settings[cfg_custom_marks] = 1;
    settings[cfg_cluster_spots_wf] = 1;
    spot_marks_refresh();
    see(7090000, "Home");
    assert(!shown_n && !spot_marks_crossed(7089000, 7090000, &tuned));
    own_list = (custom_marker_list_t){1, {{7089500, "Net", 0, 3}}};
    spot_marks_refresh();
    assert(!labels[0].hide && !labels[1].hide && shown_n == 1);
    assert(spot_marks_crossed(7089000, 7090000, &tuned) && tuned == 7090000);
    geometry();
    for (unsigned i = 0; i < MARKER_LIMIT; ++i)
        own_list.rows[i] = (custom_marker_t){7089600 + (int)i, "Crowded", 0, 3};
    own_list.count = MARKER_LIMIT;
    spot_marks_refresh();
    geometry();
    assert(shown_n == 1 && !ticks[MARKER_LIMIT].hide);
    assert(spot_marks_crossed(7089000, 7090000, &tuned) && tuned == 7090000);
    own_list.rows[MARKER_LIMIT-1].hz = 7090000;
    spot_marks_refresh();
    assert(!shown_n && !spot_marks_crossed(7089000, 7090000, &tuned));
    // Every spot under the column gets a tick even when there is no
    // space for its label. Exercise the full snap list and its cutoff.
    column = 1;
    spots_n = SPOT_LIMIT + 2;
    for (int i = 1; i < spots_n; ++i) {
        spots[i] = spots[0];
        spots[i].freq_hz += 300 + i;
    }
    spot_marks_refresh();
    geometry();
    assert(shown_n == SPOT_LIMIT && !ticks[MARKER_LIMIT + SPOT_LIMIT - 1].hide);
    assert(spot_marks_crossed(7090300, 7090350, &tuned) && tuned == 7090302);
    column = 0;
    spots_n = 1;
    own_list.count = 0;
    spot_marks_refresh();
    see(7090000, "TEST1");
    assert(shown_n == 1);
    puts("PASS  custom labels, regions, independent switches, colours, collision priority and snap");
}

static void check_channels(void) {
    select_plan(BP_PLAN_R1, false);
    channel_count = 3;
    channels[0] = (channel_t){.freq = 7090000, .name = "Field Net"};
    channels[1] = (channel_t){.freq = 7090500, .name = "Relay"};
    channels[2] = (channel_t){.freq = UINT32_MAX, .name = "Far"};
    see(7090000, "TEST1");
    settings[cfg_channel_marks] = 1;
    spot_marks_refresh();
    see(7090000, "Field Net");
    int32_t tuned;
    assert(!spot_marks_crossed(7089000, 7090000, &tuned));
    settings[cfg_cluster_spots_wf] = 0;
    settings[cfg_call_marks] = 1;
    spot_marks_refresh();
    see(7090000, "Field Net");
    settings[cfg_call_marks] = 0;
    spot_marks_update(7090000, 50000);
    assert(!labels[0].hide && !labels[1].hide && labels[2].hide);
    assert(ticks[0].x + LINE_W/2 == 400 && ticks[1].x + LINE_W/2 == 404);
    // Same centre, spectrum zoom 4 and the narrower CW spectrum in Amber Trey.
    assert(mark_x(channels[1].freq, 25000, 800) == 416);
    assert(mark_x(channels[1].freq, 25000, 400) == 208);
    assert(mark_x(7102500, 25000, 800) == -1 && mark_x(7077500, 25000, 800) == 0);
    assert(labels[0].y != labels[1].y && !strcmp(labels[1].text, "Relay"));
    geometry();
    spot_marks_update(7090500, 500);
    assert(ticks[0].x + LINE_W/2 == 0 && ticks[1].x + LINE_W/2 == 400);
    channel_count = CHANNELS_MAX;
    for (int i = 0; i < channel_count; i++)
        channels[i] = (channel_t){.freq = 7090000 + i, .name = "Crowded"};
    spot_marks_refresh();
    geometry();
    assert(!ticks[CHANNELS_MAX - 1].hide && !shown_n);
    settings[cfg_channel_marks] = 0;
    spot_marks_refresh();
    assert(ticks[0].hide && ticks[CHANNELS_MAX - 1].hide);
    puts("PASS  channel marks, span edges, independent switches, crowding and DX snap");
}

int main(void) {
    for(int i=0;i<POOL;i++){marks[i].label=&labels[i];marks[i].line=&ticks[i];}
    for(int i=0;i<BIRDIE_POOL;i++)bticks[i]=&birds[i];
    spots_n=1;
    spots[0].freq_hz=7090000;
    strcpy(spots[0].dx,"TEST1");
    ready=true;line_y0=0;tag_y0=26;
    int32_t tuned=0;
    // With no saved setting, retain both cluster visibility and spot snap.
    select_plan(BP_PLAN_R1, false);
    see(7090000, "TEST1");
    assert(spot_marks_crossed(7089000, 7090000, &tuned) && tuned == 7090000);
    settings[cfg_cluster_spots_wf] = 0;
    spot_marks_refresh();
    assert(labels[0].hide && !spot_marks_crossed(7089000, 7090000, &tuned));
    settings[cfg_cluster_spots_wf] = 1;
    settings[cfg_call_marks] = 1;
    nfilter = 0;
    int total=0;
    const int expected[BP_PLAN_COUNT][2] = {
        [BP_PLAN_R1]={49,49}, [BP_PLAN_R2]={54,54}, [BP_PLAN_R3]={55,55},
        [BP_PLAN_US_EXTRA]={56,57}, [BP_PLAN_US_ADVANCED]={55,56},
        [BP_PLAN_US_GENERAL]={53,54}, [BP_PLAN_US_TECH]={17,17}
    };
    for(int p=BP_PLAN_R1; p<BP_PLAN_COUNT; ++p) {
        for(int location=0; location<=(p>=BP_PLAN_US_EXTRA); ++location) {
            int n=check_plan(p,location);
            assert(n==expected[p][location]);
            total+=n;
        }
    }
    assert(nfilter==0);
    /* Simulate a change in the region resolved by Auto, no dial event.
     * Also test a plan change with no generation increment. */
    select_plan(BP_PLAN_R1,false);see(3690000,"3.690 SSB QRP");
    select_plan(BP_PLAN_R3,false);atomic_fetch_sub(&plan_gen,1);
    see(3690000,"3.690 SSB QRP/DV");
    select_plan(BP_PLAN_R2,false);see(3690000,"3.690 SSB QRP");
    see(7285000,"7.285 SSB QRP");
    select_plan(BP_PLAN_R1,false);see(7285000,NULL);
    select_plan(BP_PLAN_R3,false);see(7095000,"7.095 DX PHONE");
    see(18160000,NULL);
    select_plan(BP_PLAN_R2,false);see(7095000,NULL);
    see(14285000,"14.285 SSB QRP/AM");
    select_plan(BP_PLAN_US_EXTRA,false);see(14285000,"14.285 SSB QRP");
    /* Exactly 1 kHz apart. A span includes its left edge and excludes the right. */
    spot_marks_update(14285500,500);
    assert(!labels[0].hide && !strcmp(labels[0].text,"14.285 SSB QRP") && ticks[1].hide);
    assert(ticks[0].x+LINE_W/2==0);
    spot_marks_update(14285501,500);
    assert(!labels[0].hide && !strcmp(labels[0].text,"14.286 AM CALL") && ticks[1].hide);
    assert(ticks[0].x+LINE_W/2==WIDTH-1);
    spot_marks_update(14285500,10000);
    assert(!labels[0].hide && !labels[1].hide && ticks[2].hide);
    geometry();
    see(14286000,"14.286 AM CALL");
    see(3690000,"3.690 SSB QRP");
    select_plan(BP_PLAN_US_ADVANCED,false);see(3690000,NULL);
    see(7171000,"7.171 SSTV");
    select_plan(BP_PLAN_US_GENERAL,false);see(7171000,NULL);
    see(7285000,"7.285 SSB QRP");
    see(7090000,NULL);
    select_plan(BP_PLAN_US_GENERAL,true);see(7090000,"7.090 SSB QRP");
    select_plan(BP_PLAN_US_GENERAL,false);see(7090000,NULL);
    see(7074000,"7.074 FT8");
    select_plan(BP_PLAN_US_GENERAL,false);see(21140000,"21.140 FT4");
    select_plan(BP_PLAN_US_TECH,false);see(21140000,NULL);
    select_plan(BP_PLAN_US_EXTRA,false);see(21140000,"21.140 FT4");
    select_plan(BP_PLAN_US_TECH,false);see(7074000,NULL);
    see(7090000,NULL);see(7180000,NULL);see(7285000,NULL);
    see(14060000,NULL);see(14285000,NULL);see(29600000,NULL);
    see(7030000,"7.030 CW QRP");see(28074000,"28.074 FT8");
    see(28360000,"28.360 SSB QRP");see(50125000,"50.125 SSB CALL");
    see(52525000,"52.525 FM SIMPLEX");
    select_plan(BP_PLAN_R2,false);see(52525000,NULL);
    select_plan(BP_PLAN_R1,false);see(51510000,"51.510 FM CALL");
    for(int p=BP_PLAN_R1;p<BP_PLAN_COUNT;++p){
        select_plan(p,false);settings[cfg_cluster_spots_wf]=0;
        settings[cfg_call_marks]=1;spot_marks_update(7090000,5000);spot_marks_refresh();
        assert(!birds[0].hide && !shown_n && !spot_marks_crossed(7089000,7090000,&tuned));
        settings[cfg_call_marks]=0;timer_cb(NULL);
        assert(labels[0].hide && ticks[0].hide && !birds[0].hide);
        settings[cfg_cluster_spots_wf]=1;spot_marks_refresh();
        assert(!labels[0].hide && !strcmp(labels[0].text,"TEST1") && labels[0].color==TC_alert);
        assert(spot_marks_crossed(7089000,7090000,&tuned)&&tuned==7090000);
        settings[cfg_call_marks]=1;timer_cb(NULL);
        assert(!shown_n && (labels[0].hide || strcmp(labels[0].text,"TEST1")));
    }
    check_custom();
    check_channels();
    spot_marks_update(21285000,0);assert(ticks[0].hide && birds[0].hide);
    printf("PASS  %d visible marks over 11 plan/location cases, %d layout checks, Auto, DX snap and birdies\n",
           total,total*3*2*9);
}
