/* Real Modes menu and LVGL. No radio, app startup or audio service is linked. */
#include "dialog_modes.c"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint32_t lv_tick_mono_now=1000;
params_t params;
lv_group_t *keyboard_group;
lv_style_t popup_style;
ParamInt *cfg_ft8_protocol;
static unsigned launches;
static bool missing_icons;
static lv_color_t pixels[800*480],buffer[800*480];
static const uint32_t icon_pixels[36*36]={[0 ... 36*36-1]=0xffa0b0c0};
static const lv_img_dsc_t icon={.header={.cf=LV_IMG_CF_TRUE_COLOR_ALPHA,.w=36,.h=36},
    .data_size=sizeof(icon_pixels),.data=(const uint8_t *)icon_pixels};
void main_screen_start_app(press_action_t a){(void)a;launches++;}
void dialog_destruct(void){launches++;}
void param_i_set(ParamInt *p,int32_t v){(void)p;(void)v;launches++;}
void dialog_psk_set_mode(bool v){(void)v;launches++;}
void buttons_load_page(buttons_page_t *p){(void)p;}
uint16_t radio_change_vol(int16_t v){(void)v;launches++;return 0;}
void voice_say_text_fmt(const char *s,...){(void)s;}
void voice_delay_say_text_fmt(const char *s,...){(void)s;}
void voice_focus_quiet(lv_obj_t *o){(void)o;}
const char *i18n_tr(const char *s){return s;}
uint32_t theme_hex(theme_color_t c){
    switch(c){
        case TC_sel_border:return 0xffcc33;case TC_panel_border:return 0x4a5560;
        case TC_sel_bg:return 0x554828;case TC_chip:return 0x18212a;
        case TC_sel_text:return 0xffffff;case TC_text:return 0xe0e5eb;
        case TC_text_dim:return 0x929aa3;case TC_accent:return 0xddbb66;
        default:return 0x101820;
    }
}
lv_obj_t *theme_icon_img(lv_obj_t *p,const char *n,int z,lv_color_t c){
    (void)n;(void)z;if(missing_icons)return NULL;
    lv_obj_t *o=lv_img_create(p);lv_img_set_src(o,&icon);
    lv_obj_set_style_img_recolor_opa(o,LV_OPA_COVER,0);lv_obj_set_style_img_recolor(o,c,0);return o;
}
static void flush(lv_disp_drv_t *d,const lv_area_t *a,lv_color_t *src){
    int w=a->x2-a->x1+1;
    for(int y=a->y1;y<=a->y2;y++)memcpy(pixels+y*800+a->x1,src+(y-a->y1)*w,w*sizeof(*src));
    lv_disp_flush_ready(d);
}
static void draw(void){lv_refr_now(NULL);}
static void snapshot(const char *dir,const char *name){
    char path[1024];snprintf(path,sizeof(path),"%s/%s.ppm",dir,name);
    FILE *f=fopen(path,"wb");assert(f);fprintf(f,"P6\n800 480\n255\n");
    for(int i=0;i<800*480;i++){fputc(pixels[i].ch.red,f);fputc(pixels[i].ch.green,f);fputc(pixels[i].ch.blue,f);}fclose(f);
}
static void stable_layout(const lv_area_t reference[MODES_N][3]){
    lv_obj_update_layout(dialog.obj);
    for(int i=0;i<MODES_N;i++){
        assert(lv_obj_get_style_border_width(rows[i],0)==(tiles?1:0));
        for(unsigned j=0;j<lv_obj_get_child_cnt(rows[i]);j++){
            lv_area_t a;lv_obj_get_coords(lv_obj_get_child(rows[i],j),&a);
            assert(!memcmp(&a,&reference[i][j],sizeof(a)));
        }
        lv_area_t area;lv_obj_get_coords(rows[i],&area);
        int x=(area.x1+area.x2)/2,y=area.y1;
        lv_color_t border=lv_color_hex(theme_hex(TC_sel_border));
        if(i==sel){assert(pixels[y*800+x].full==border.full);assert(pixels[(y+1)*800+x].full==border.full);}
        else if(tiles){assert(pixels[(y+1)*800+x].full!=border.full);}
    }
}
static void key(uint32_t code){lv_event_send(dialog.obj,LV_EVENT_KEY,&code);draw();}
static void exercise(bool grid,int remembered,const char *dir,const char *name){
    params.icon_menus.x=grid;last_used=remembered;construct_cb(lv_scr_act());draw();
    lv_area_t reference[MODES_N][3]={0};
    for(int i=0;i<MODES_N;i++)for(unsigned j=0;j<lv_obj_get_child_cnt(rows[i]);j++)
        lv_obj_get_coords(lv_obj_get_child(rows[i],j),&reference[i][j]);
    stable_layout(reference);
    for(int repeat=0;repeat<2;repeat++){
        for(int i=sel;i<MODES_N-1;i++){key(LV_KEY_RIGHT);stable_layout(reference);}
        for(int i=sel;i>0;i--){key(LV_KEY_LEFT);stable_layout(reference);}
        key(LV_KEY_LEFT);stable_layout(reference);
        for(int i=0;i<MODES_N+1;i++){key(LV_KEY_DOWN);stable_layout(reference);}
        for(int i=0;i<MODES_N+1;i++){key(LV_KEY_UP);stable_layout(reference);}
    }
    snapshot(dir,name);destruct_cb();lv_obj_del(dialog.obj);dialog.obj=NULL;draw();
}
int main(int argc,char **argv){
    assert(argc==2);lv_init();keyboard_group=lv_group_create();
    static lv_disp_draw_buf_t buf;static lv_disp_drv_t driver;
    lv_disp_draw_buf_init(&buf,buffer,NULL,800*480);lv_disp_drv_init(&driver);
    driver.hor_res=800;driver.ver_res=480;driver.draw_buf=&buf;driver.flush_cb=flush;lv_disp_drv_register(&driver);
    lv_obj_set_style_bg_color(lv_scr_act(),lv_color_hex(0x101820),0);
    lv_style_init(&popup_style);lv_style_set_pad_all(&popup_style,0);
    exercise(true,-1,argv[1],"modes-grid");
    exercise(true,MODES_N-1,argv[1],"modes-grid-last");
    missing_icons=true;exercise(true,4,argv[1],"modes-grid-fallback");
    exercise(false,-1,argv[1],"modes-list");
    exercise(false,MODES_N-1,argv[1],"modes-list-last");
    assert(!launches);
    puts("PASS: real Modes menu, icon/list selection frames, unchanged icon/text bounds through forward/reverse/up/down/end selections, last-used/reopen, missing icons, 2px frame pixels; no app launch or RF");
}
