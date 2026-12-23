#ifndef N57_UI_H
#define N57_UI_H
#include "core.h"
#include "lvgl.h"
typedef struct {
 lv_obj_t *screen,*status,*values[N57_SIGNALS],*gauge[2],*chart,*detail,*fps;
 lv_meter_indicator_t *needle[2];
 unsigned gauge_id[2];int dial_min[2],dial_max[2];float dial_scale[2]; /* signal and range of each dial */
 lv_chart_series_t *series[3];
 const lv_font_t *value_fonts[N57_SIGNALS];
 lv_obj_t *bars[N57_SIGNALS]; /* level bars of the Driving presentations */
 float bar_min[N57_SIGNALS],bar_max[N57_SIGNALS];
 lv_obj_t *seg[24]; /* RPM shift lights */
 unsigned seg_count,seg_lit;
 unsigned page,detail_id;int width,height;
 unsigned long key,chart_key; /* rebuild / chart refresh only when these change */
 int needle_value[2];
 char fps_text[16];
 float needle_shown[2];
 unsigned ease; /* 1: needles glide every frame; 0: jump to each sample (slow renderer) */ /* eased needle position, value units */
} N57Ui;
/* Areas that changed in the frame being flushed (call from flush_cb, last flush). */
unsigned n57_ui_dirty(lv_area_t *out,unsigned max);
int n57_ui_init(N57Ui *ui,int width,int height);
void n57_ui_update(N57Ui *ui,const N57Model *model,uint32_t now);
void n57_ui_fps(N57Ui *ui,unsigned tenths); /* measured overlay frame rate x10 */
void n57_ui_finish(N57Ui *ui);
#endif
