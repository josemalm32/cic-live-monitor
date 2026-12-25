/* The graphic view of the app for the web editor: ui.c and screens.c as they run in the car, without the car.
 * Built by tools/build_web.py. The tests build the same file for this computer and compare the pictures. */
#include "n57/ui.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static N57Ui ui;static N57Model model;static N57Screens screens;
static lv_disp_draw_buf_t buffer;static lv_disp_drv_t driver;static lv_disp_t *display;
static unsigned char pixels[1280*480*4];
static char text[N57_SCREENS_BYTES+2];
static unsigned line,painted,built;static int rc;
static void flush(lv_disp_drv_t *d,const lv_area_t *a,lv_color_t *c){(void)a;(void)c;painted=1;lv_disp_flush_ready(d);}
/* 1280 or 800 wide. */
int live_open(int width)
{
 if(width!=1280 && width!=800)return -1;
 if(display){n57_ui_finish(&ui);lv_disp_remove(display);}
 else lv_init();
 memset(pixels,0,sizeof pixels);
 lv_disp_draw_buf_init(&buffer,pixels,NULL,(uint32_t)width*480u);
 lv_disp_drv_init(&driver);driver.hor_res=(lv_coord_t)width;driver.ver_res=480;
 driver.flush_cb=flush;driver.draw_buf=&buffer;driver.direct_mode=1;
 display=lv_disp_drv_register(&driver);
 if(!built){n57_init(&model,1);strcpy(model.identity,"DDE / D73N57B0");built=1;}
 return display?n57_ui_init(&ui,width,480):-1;
}
char *live_text(void){return text;}
unsigned live_text_size(void){return N57_SCREENS_BYTES+1u;}
/* Takes the size bytes written at live_text. 0 = accepted and in use, otherwise the reason, with its line. */
int live_load(unsigned size)
{
 static N57Screens fresh;
 rc=n57_screens_parse(text,size,&fresh,&line);
 if(rc)return rc;
 screens=fresh;model.screens=screens.pages?&screens:NULL;model.screens_serial++;
 return 0;
}
unsigned live_line(void){return line;}
const char *live_reason(void){return n57_screens_error(rc);}
unsigned live_signals(void){return N57_DPF_DIFF_FLT;}
const char *live_key(unsigned id){return n57_signal_key(id);}
const char *live_unit(unsigned id){return n57_display_unit(&model,id);}
double live_min(unsigned id){return n57_definition[id].min;}
double live_max(unsigned id){return n57_definition[id].max;}
/* Signals of the engine, as two halves of the mask. */
void live_engine(int diesel,unsigned low,unsigned high)
{
 strcpy(model.identity,diesel?"DDE / D73N57B0":"DME / MSD80");
 n57_available(&model,(N57Mask)high<<32|low);
}
void live_language(int spanish){model.spanish=spanish!=0;}
/* 0..4 = usual page, 5 and more = page of the file. */
void live_page(unsigned page){model.page=page;}
unsigned live_shown(void){return model.page;}
/* Made-up values of a drive at the given time. */
void live_drive(unsigned now)
{
 unsigned i;double wave=0.5+0.35*sin((double)(now%20000u)/3183.1);
 model.demo=1;n57_demo(&model,now);
 for(i=0;i<N57_BOOST;i++)if(!(model.available>>i&1u))model.sample[i].quality=N57_MISSING;
  else if(!n57_valid(&model,i,now))
   n57_sample(&model,i,n57_definition[i].min+(n57_definition[i].max-n57_definition[i].min)*wave,now,N57_DEMO);
 for(;i<N57_DPF_DIFF_FLT;i++)if(!(model.available>>i&1u))model.sample[i].quality=N57_MISSING;
 n57_tick(&model,now);
}
/* Paints what changed. 1 = there is a new picture. */
int live_draw(unsigned now)
{
 painted=0;ui.ease=0;n57_ui_update(&ui,&model,now);lv_refr_now(display);return (int)painted;
}
unsigned char *live_pixels(void){return pixels;} /* BGRA */
/* Where the cells of a page are: left, top, width and height of one. */
int live_grid(unsigned what){int g[4];n57_ui_grid(&ui,g);return what<4?g[what]:0;}
