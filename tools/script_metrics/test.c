/* Real tiny_ttf/CFF metrics and pixel equivalence; no radio hardware needed. */
#include "lvgl/lvgl.h"
#include "src/fonts/script_metrics.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

uint32_t lv_tick_mono_now = 1000;
static uint32_t pixels[400*240], reference[400*240], drawbuf[400*240];
static unsigned calls;
static bool (*real_dsc)(const lv_font_t *, lv_font_glyph_dsc_t *, uint32_t, uint32_t);
static bool counted(const lv_font_t *f, lv_font_glyph_dsc_t *d, uint32_t c, uint32_t n) {
    calls++;
    return real_dsc(f,d,c,n);
}
static void equal(lv_font_t *a, lv_font_t *b, uint32_t c, uint32_t n) {
    lv_font_glyph_dsc_t x={0}, y={0};
    bool found=a->get_glyph_dsc(a,&x,c,n);
    assert(found==b->get_glyph_dsc(b,&y,c,n));
    if (!found) return;
    assert(x.adv_w==y.adv_w && x.box_w==y.box_w && x.box_h==y.box_h);
    assert(x.ofs_x==y.ofs_x && x.ofs_y==y.ofs_y && x.bpp==y.bpp && x.is_placeholder==y.is_placeholder);
}
static void flush(lv_disp_drv_t *d,const lv_area_t *a,lv_color_t *p) {
    int w=a->x2-a->x1+1;
    for(int y=a->y1;y<=a->y2;y++) memcpy(pixels+y*400+a->x1,p+(y-a->y1)*w,(size_t)w*4);
    lv_disp_flush_ready(d);
}
static void frame(lv_font_t *base,lv_font_t *cached) {
    lv_obj_t *label=lv_label_create(lv_scr_act());
    lv_obj_set_width(label,340);
    lv_font_glyph_dsc_t glyph;
    bool chinese=base->get_glyph_dsc(base,&glyph,0x6587,0);
    lv_label_set_text(label,chinese ? "设置菜单 蓝牙 信息 常规\n电台名称 日期 时间 音频 显示 网络\nAV To 12:34 ABC" : "AV To 12:34 ABC\nWireless Bluetooth settings\nAudio display controls");
    lv_obj_set_style_text_font(label,base,0);
    lv_refr_now(NULL);
    memcpy(reference,pixels,sizeof(pixels));
    script_metrics_t *cache=(script_metrics_t *)cached->dsc;
    memset(cache->entries,0,sizeof(cache->entries));
    lv_obj_set_style_text_font(label,cached,0);
    lv_refr_now(NULL);
    assert(memcmp(reference,pixels,sizeof(pixels))==0);
    lv_obj_invalidate(label);lv_refr_now(NULL);
    assert(memcmp(reference,pixels,sizeof(pixels))==0);
    lv_obj_del(label);lv_refr_now(NULL);
}
static double ms(void) {
    struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);
    return t.tv_sec*1000.0+t.tv_nsec/1e6;
}
static void check(const void *data,size_t size,int em) {
    lv_font_t *base=lv_tiny_ttf_create_data_ex(data,size,em,300*em*em);
    assert(base);
    base->fallback=LV_FONT_DEFAULT;
    lv_font_t *cached=script_metrics_font(base);
    assert(cached && cached!=base);
    uint32_t special[]={0,9,10,31,32,'A','V','T','o',0x200c,0xf8ff,0x4e2d,0x6587,0x10ffff};
    for(unsigned round=0;round<3;round++) {
        for(unsigned i=0;i<sizeof(special)/sizeof(*special);i++)
            for(unsigned j=0;j<sizeof(special)/sizeof(*special);j++) equal(base,cached,special[i],special[j]);
        /* More pairs than the bounded cache: exercise collisions and replacement. */
        for(uint32_t c=0x4e00;c<0x9fff;c+=7) equal(base,cached,c,c+round);
    }
    real_dsc=base->get_glyph_dsc;base->get_glyph_dsc=counted;
    lv_font_glyph_dsc_t d;
    cached->get_glyph_dsc(cached,&d,0x6587,0x4e2d);
    calls=0;
    double start=ms();
    for(unsigned i=0;i<10000;i++) cached->get_glyph_dsc(cached,&d,0x6587,0x4e2d);
    double hit_ms=ms()-start;
    assert(calls==0);
    start=ms();
    for(unsigned i=0;i<10000;i++) base->get_glyph_dsc(base,&d,0x6587,0x4e2d);
    double original_ms=ms()-start;
    base->get_glyph_dsc=real_dsc;
    frame(base,cached);
    printf("em %d: exact metrics, eviction and cold/warm frame pixels passed; 10k queries %.2f -> %.2f ms; cache %zu bytes\n",em,original_ms,hit_ms,sizeof(script_metrics_t));
    lv_mem_free((void *)cached->dsc);
    lv_tiny_ttf_destroy(base);
}
int main(int argc,char **argv) {
    assert(argc>=2);lv_init();
    static lv_disp_draw_buf_t buf;static lv_disp_drv_t drv;
    lv_disp_draw_buf_init(&buf,drawbuf,NULL,400*240);lv_disp_drv_init(&drv);
    drv.hor_res=400;drv.ver_res=240;drv.draw_buf=&buf;drv.flush_cb=flush;lv_disp_drv_register(&drv);
    for(int arg=1;arg<argc;arg++) {
        FILE *f=fopen(argv[arg],"rb");assert(f);fseek(f,0,SEEK_END);size_t size=ftell(f);rewind(f);
        void *data=malloc(size);assert(data);assert(fread(data,1,size,f)==size);fclose(f);
        for(int em=12;em<=36;em+=6) check(data,size,em);
        free(data);
    }
    puts("script metrics regression passed");
}
