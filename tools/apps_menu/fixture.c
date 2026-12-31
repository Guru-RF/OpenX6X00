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
static press_action_t launched;
static uint32_t pixels[800*480],reference[800*480],buffer[800*480];
static const uint32_t icon_pixels[36*36]={[0 ... 36*36-1]=0xffa0b0c0};
static const lv_img_dsc_t icon={.header={.cf=LV_IMG_CF_TRUE_COLOR_ALPHA,.w=36,.h=36},
                              .data_size=sizeof(icon_pixels),.data=(const uint8_t*)icon_pixels};
size_t param_t_get(const ParamText *p,char *out,size_t n){(void)p;snprintf(out,n,"%s",hidden_apps);return strlen(out);}
void param_i_set(ParamInt *p,int32_t v){(void)p;(void)v;launches++;}
void main_screen_start_app(press_action_t action){launched=action;launches++;}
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
/* Feed a released encoder detent or a pointer sample through LVGL's normal indev read. */
static void read_sample(lv_indev_drv_t *drv, lv_indev_data_t *data) {
    lv_indev_data_t *sample = drv->user_data;
    *data = *sample;
    sample->enc_diff = 0;
}

static void check_wrap(int start_app, int drag_px) {
    lv_indev_data_t touch = {0}, turn = {0};
    lv_indev_drv_t pointer, encoder;
    lv_indev_drv_init(&pointer);
    pointer.type = LV_INDEV_TYPE_POINTER;
    pointer.read_cb = read_sample;
    pointer.user_data = &touch;
    pointer.scroll_throw = 100;  /* stop on release at the requested clipping depth */
    lv_indev_t *finger = lv_indev_drv_register(&pointer);
    lv_indev_drv_init(&encoder);
    encoder.type = LV_INDEV_TYPE_ENCODER;
    encoder.read_cb = read_sample;
    encoder.user_data = &turn;
    lv_indev_t *knob = lv_indev_drv_register(&encoder);
    lv_indev_set_group(knob, keyboard_group);

    build(start_app);
    int edge = sel;
    assert(edge == 0 || edge == shown_n - 1);
    assert(apps[shown[shown_n - 1]].id == APPID_SETTINGS);
    memcpy(reference, pixels, sizeof(pixels));  /* clean highlight before the pointer takes focus */
    lv_area_t view, tile;
    lv_obj_get_content_coords(lv_obj_get_parent(tiles[edge]), &view);
    int direction = edge == 0 ? -1 : 1;
    touch.point.x = view.x1 + 80;
    touch.point.y = edge == 0 ? view.y2 - 30 : view.y1 + 30;
    touch.state = LV_INDEV_STATE_PRESSED;
    lv_indev_read_timer_cb(pointer.read_timer);
    touch.point.y += direction * drag_px;
    lv_indev_read_timer_cb(pointer.read_timer);
    touch.state = LV_INDEV_STATE_RELEASED;
    lv_indev_read_timer_cb(pointer.read_timer);
    lv_tick_mono_now += 100;
    lv_timer_handler();
    draw();

    lv_obj_get_coords(tiles[edge], &tile);
    int clipped = edge == 0 ? view.y1 - tile.y1 : tile.y2 - view.y2;
    assert(clipped > 0);
    assert((clipped >= TILE_H) == (drag_px >= TILE_H));
    assert(!lv_indev_get_scroll_obj(finger));

    /* One detent across the boundary, then one back to the original tile. */
    for (int i = 0; i < 2; i++) {
        int target = i == 0 ? shown_n - 1 - edge : edge;
        clear_metrics();
        turn.enc_diff = i == 0 ? direction : -direction;
        lv_indev_read_timer_cb(encoder.read_timer);
        draw();
        assert(sel == target && styled_sel == target && sel_app == shown[target]);
        lv_obj_get_coords(tiles[target], &tile);
        printf("edge=%d clipped=%d detent=%d app=%s tile_y=%d..%d view_y=%d..%d flushes=%u pixels=%u\n",
               edge, clipped, i + 1, apps[sel_app].name, tile.y1, tile.y2, view.y1, view.y2, flush_count, flush_pixels);
        assert(tile.y1 >= view.y1 && tile.y2 <= view.y2);
        assert(flush_count > 0);
        assert(lv_group_get_focused(keyboard_group) == dialog.obj && lv_group_get_editing(keyboard_group));
        check_frame();
    }
    assert(memcmp(reference, pixels, sizeof(pixels)) == 0);

    /* Let a stray async activation run before checking the service stubs. */
    lv_tick_mono_now += 100;
    lv_timer_handler();
    assert(!launches);
    destroy();
    assert(!lv_group_get_focused(keyboard_group));
    lv_indev_delete(knob);
    lv_indev_delete(finger);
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
/* Follow a real tile click through the asynchronous APP dispatch to the startup stub. */
static void check_voice_tile(app_id_t id, press_action_t action) {
    build(0);
    int i = 0;
    while (i < shown_n && apps[shown[i]].id != id) i++;
    assert(i < shown_n && !launches);
    lv_event_send(tiles[i], LV_EVENT_CLICKED, NULL);
    lv_tick_mono_now += 100;
    lv_timer_handler();
    assert(launches == 1 && launched == action);
    launches = 0;
    destroy();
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
    check_wrap(0, 120);
    check_wrap(0, 24);
    check_wrap(APPS_N - 1, 120);
    check_wrap(APPS_N - 1, 24);
    hidden_apps="modes,scan";
    check_wrap(0, 24);
    hidden_apps="";
    unsigned local=pair(0,1,"single step"),back=pair(1,0,"reverse step");
    assert(local<35000&&back<35000);
    pair(0,4,"next row");pair(15,16,"scroll into fifth row");
    pair(APPS_N-1,0,"scroll to first tile");pair(0,APPS_N-1,"last tile");
    hidden_apps="scan,zello,dmr";pair(0,5,"hidden apps compacted");
    hidden_apps="";pair(12,13,"reopen with remembered selection");
    /* Larger line metrics exercise the centring policy used by alternate theme fonts. */
    sony_22.line_height=22;sony_16.line_height=17;pair(0,1,"larger font line heights");
    sony_22.line_height=17;sony_16.line_height=12;
    check_voice_tile(APPID_SVX, ACTION_APP_SVX);
    check_voice_tile(APPID_MIC_SHY, ACTION_APP_MIC_SHY);
    check_voice_tile(APPID_ALLSTAR, ACTION_APP_ALLSTAR);
    check_voice_tile(APPID_ECHOLINK, ACTION_APP_ECHOLINK);
    check_voice_tile(APPID_DMR, ACTION_APP_DMR);
    check_voice_tile(APPID_DV, ACTION_APP_DV);
    if(argc>1){build(0);snapshot(argv[1]);destroy();}
    assert(!launches);puts("PASS: voice tile actions, vertically centred text, fixed icon/text bounds, 2px selection overlay, exact pixels, local invalidation, scroll, hidden apps, reopen and no-op selection");
}
