/* Full-grid styling reference with the same fixed content area and selection overlay. */
static void legacy_show_sel(void) {
    for (int i = 0; i < shown_n; i++) {
        bool on = i == sel;

        lv_obj_set_style_border_color(tiles[i], on ? TC(sel_border) : TC(panel_border), 0);
        lv_obj_set_style_bg_color(tiles[i], on ? TC(sel_bg) : TC(chip), 0);
        lv_obj_set_style_text_color(lv_obj_get_child(tiles[i], 1), on ? TC(sel_text) : TC(text), 0);
        lv_obj_set_style_text_color(lv_obj_get_child(tiles[i], 2), on ? TC(sel_text) : TC(text_dim), 0);
        lv_obj_set_style_img_recolor(lv_obj_get_child(tiles[i], 0), on ? TC(sel_text) : TC(accent), 0);
    }
    lv_obj_scroll_to_view(tiles[sel], LV_ANIM_OFF);
    styled_sel = sel;
    sel_app = shown[sel];
}
/* Included after the real apps_menu.c and its previous full-grid show_sel(). */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
uint32_t lv_tick_mono_now=1000;
lv_group_t *keyboard_group;
lv_style_t popup_style;
ParamText *cfg_apps_hidden=(ParamText*)1;
ParamInt *cfg_walkie=(ParamInt*)2;
static const char *hidden_apps="";
static unsigned launches,flush_pixels,flush_count,style_changes;
static uint32_t pixels[800*480],reference[800*480],buffer[800*480];
static const uint32_t icon_pixels[36*36]={[0 ... 36*36-1]=0xffa0b0c0};
static const lv_img_dsc_t icon={.header={.cf=LV_IMG_CF_TRUE_COLOR_ALPHA,.w=36,.h=36},
                              .data_size=sizeof(icon_pixels),.data=(const uint8_t*)icon_pixels};
size_t param_t_get(const ParamText *p,char *out,size_t n){(void)p;snprintf(out,n,"%s",hidden_apps);return strlen(out);}
void param_i_set(ParamInt *p,int32_t v){(void)p;(void)v;launches++;}
void main_screen_start_app(press_action_t action){(void)action;launches++;}
void dialog_destruct(void){launches++;}
void screen_rec_toggle(void){launches++;}
void buttons_load_page(buttons_page_t *page){(void)page;}
uint16_t radio_change_vol(int16_t value){(void)value;launches++;return 0;}
void voice_say_text_fmt(const char *s,...){(void)s;}
void voice_delay_say_text_fmt(const char *s,...){(void)s;}
void voice_focus_quiet(lv_obj_t *obj){(void)obj;}
const char *i18n_tr(const char *s){return s;}
uint32_t theme_hex(theme_color_t c){
    switch(c){
        case TC_sel_border:return 0x66ddff;case TC_panel_border:return 0x4a5560;
        case TC_sel_bg:return 0x184868;case TC_chip:return 0x18212a;
        case TC_sel_text:return 0xffffff;case TC_text:return 0xe0e5eb;
        case TC_text_dim:return 0x929aa3;case TC_accent:return 0x66ccaa;
        default:return 0x101820;
    }
}
lv_obj_t *theme_icon_img(lv_obj_t *parent,const char *name,int size,lv_color_t color){
    (void)size;(void)name;
    lv_obj_t *img=lv_img_create(parent);lv_img_set_src(img,&icon);
    lv_obj_set_style_img_recolor_opa(img,LV_OPA_COVER,0);
    lv_obj_set_style_img_recolor(img,color,0);return img;
}
static void flush(lv_disp_drv_t *d,const lv_area_t *a,lv_color_t *src){
    int w=a->x2-a->x1+1,h=a->y2-a->y1+1;
    for(int y=0;y<h;y++)memcpy(pixels+(a->y1+y)*800+a->x1,src+y*w,(size_t)w*4);
    flush_pixels+=(unsigned)(w*h);flush_count++;lv_disp_flush_ready(d);
}
static void changed(lv_event_t *e){(void)e;style_changes++;}
static void draw(void){lv_refr_now(NULL);}
static void clear_metrics(void){flush_pixels=flush_count=style_changes=0;}
static void check_text_center(void) {
    for(int i=0;i<shown_n;i++) {
        lv_area_t tile,name,sub;
        lv_obj_get_coords(tiles[i],&tile);
        lv_obj_get_coords(lv_obj_get_child(tiles[i],1),&name);
        lv_obj_get_coords(lv_obj_get_child(tiles[i],2),&sub);
        assert(abs((name.y1-tile.y1)-(tile.y2-sub.y2))<=1);
        assert(sub.y1-name.y2-1==4);
        assert(name.y1>tile.y1&&sub.y2<tile.y2);
    }
}
static void build(int selected_app){
    sel_app=selected_app;construct_cb(lv_scr_act());
    for(int i=0;i<shown_n;i++)lv_obj_add_event_cb(tiles[i],changed,LV_EVENT_STYLE_CHANGED,NULL);
    draw();check_text_center();clear_metrics();
}
static void destroy(void){destruct_cb();lv_obj_del(dialog.obj);dialog.obj=NULL;draw();}
static void content_coords(lv_area_t coords[APPS_N][3]) {
    lv_obj_update_layout(dialog.obj);
    for(int i=0;i<shown_n;i++) {
        lv_area_t tile;lv_obj_get_coords(tiles[i],&tile);
        assert(lv_obj_get_style_border_width(tiles[i],0)==1);
        for(int j=0;j<3;j++) {
            lv_obj_get_coords(lv_obj_get_child(tiles[i],j),&coords[i][j]);
            lv_area_move(&coords[i][j],-tile.x1,-tile.y1);
        }
    }
}
static void unchanged_content(lv_area_t before[APPS_N][3]) {
    lv_area_t after[APPS_N][3];content_coords(after);
    assert(memcmp(before,after,(size_t)shown_n*sizeof(after[0]))==0);
    check_text_center();
}
static void check_frame(void) {
    lv_area_t tile;lv_obj_get_coords(tiles[sel],&tile);
    int y=(tile.y1+tile.y2)/2;
    assert(y>=0&&y<480);
    /* The second pixel is the overlaid selection frame, beyond the fixed 1px layout border. */
    assert(pixels[y*800+tile.x1+1]==TC(sel_border).full);
    assert(pixels[y*800+tile.x1+2]==TC(sel_bg).full);
}
static unsigned pair(int start_app,int target,const char *label){
    lv_area_t before[APPS_N][3];
    build(start_app);content_coords(before);
    assert(target>=0&&target<shown_n);sel=target;legacy_show_sel();draw();unchanged_content(before);check_frame();
    unsigned old_pixels=flush_pixels,old_changes=style_changes;
    memcpy(reference,pixels,sizeof(pixels));destroy();
    build(start_app);content_coords(before);sel=target;show_sel();draw();unchanged_content(before);check_frame();
    assert(memcmp(reference,pixels,sizeof(pixels))==0);
    assert(styled_sel==target&&sel_app==shown[target]);
    unsigned new_pixels=flush_pixels,new_changes=style_changes;
    printf("%s: legacy %u px/%u style events; incremental %u px/%u style events; pixels identical\n",
           label,old_pixels,old_changes,new_pixels,new_changes);
    /* Colour changes and the overlay must not trigger layout style events. */
    assert(new_changes==0);
    if(start_app!=shown[target])assert(old_pixels>=new_pixels);
    clear_metrics();show_sel();draw();assert(!flush_pixels&&!style_changes);
    destroy();return new_pixels;
}
static void snapshot(const char *path) {
    lv_img_dsc_t *img=lv_snapshot_take(lv_scr_act(),LV_IMG_CF_TRUE_COLOR);assert(img);
    FILE *f=fopen(path,"wb");assert(f);
    fprintf(f,"P6\n%u %u\n255\n",img->header.w,img->header.h);
    const lv_color_t *p=(const lv_color_t *)img->data;
    for(unsigned i=0;i<img->header.w*img->header.h;i++) {
        fputc(p[i].ch.red,f);fputc(p[i].ch.green,f);fputc(p[i].ch.blue,f);
    }
    fclose(f);lv_snapshot_free(img);
}
int main(int argc,char **argv){
    lv_init();keyboard_group=lv_group_create();
    static lv_disp_draw_buf_t draw_buf;static lv_disp_drv_t driver;
    lv_disp_draw_buf_init(&draw_buf,(lv_color_t*)buffer,NULL,800*480);
    lv_disp_drv_init(&driver);driver.hor_res=800;driver.ver_res=480;
    driver.draw_buf=&draw_buf;driver.flush_cb=flush;lv_disp_drv_register(&driver);
    lv_obj_set_style_bg_color(lv_scr_act(),lv_color_hex(0x101820),0);
    lv_style_init(&popup_style);lv_style_set_pad_all(&popup_style,0);
    unsigned local=pair(0,1,"single step"),back=pair(1,0,"reverse step");
    assert(local<35000&&back<35000);
    pair(0,4,"next row");pair(15,16,"scroll into fifth row");
    pair(24,0,"scroll to first tile");pair(0,24,"last tile");
    hidden_apps="scan,zello,dmr";pair(0,5,"hidden apps compacted");
    hidden_apps="";pair(12,13,"reopen with remembered selection");
    /* Larger line metrics exercise the centring policy used by alternate theme fonts. */
    sony_22.line_height=22;sony_16.line_height=17;pair(0,1,"larger font line heights");
    sony_22.line_height=17;sony_16.line_height=12;
    if(argc>1){build(0);snapshot(argv[1]);destroy();}
    assert(!launches);puts("PASS: vertically centred text, fixed icon/text bounds, 2px selection overlay, exact pixels, local invalidation, scroll, hidden apps, reopen and no-op selection");
}
