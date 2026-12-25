#include "n57/ui.h"
#include "n57/diag.h"
#include "n57/screens.h"
#include <cicfw/app.h>
#include "cicfw/lvgl.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/engine.h"
static unsigned char *pixels;static unsigned width,height,presents;static unsigned long sent;
static void flush(lv_disp_drv_t *d,const lv_area_t *a,lv_color_t *c){
 /* Direct mode, as CFW does: LVGL drew into pixels already. */
 assert(a->x1>=0 && a->y1>=0 && a->x2<(int)width && a->y2<(int)height && (unsigned char *)c==pixels);
 if(!lv_disp_flush_is_last(d)){lv_disp_flush_ready(d);return;}
 {lv_disp_t *display=_lv_refr_get_disp_refreshing();unsigned k;assert(display->inv_p);
  for(k=0;k<display->inv_p;k++)if(!display->inv_area_joined[k])sent+=lv_area_get_size(&display->inv_areas[k]);}
 ++presents;lv_disp_flush_ready(d);
}
static void opaque(void){unsigned i;for(i=0;i<width*height;i++)assert(pixels[i*4+3]==0xff);}
static int has_text(lv_obj_t *o,const char *wanted){
 unsigned i;if(lv_obj_check_type(o,&lv_label_class) && !strcmp(lv_label_get_text(o),wanted))return 1;
 for(i=0;i<lv_obj_get_child_cnt(o);i++)if(has_text(lv_obj_get_child(o,(int)i),wanted))return 1;
 return 0;
}
static void image(const char *path){
 opaque();
 FILE *f=fopen(path,"wb");unsigned i;assert(f);fprintf(f,"P6\n%u %u\n255\n",width,height);
 for(i=0;i<width*height;i++){unsigned char rgb[3]={pixels[i*4+2],pixels[i*4+1],pixels[i*4]};assert(fwrite(rgb,1,3,f)==3);}
 assert(!fclose(f));
}
/* Every control inside its parent, and no two panels or dials on top of each other. */
static void fits(lv_obj_t *screen){
 unsigned i,j,n=lv_obj_get_child_cnt(screen);
 for(i=0;i<n;i++){
  lv_area_t a,b,x;lv_obj_t *o=lv_obj_get_child(screen,(int)i);lv_obj_get_coords(o,&a);
  assert(a.x1>=0 && a.y1>=0 && a.x2<(int)width && a.y2<(int)height);
  if(lv_obj_check_type(o,&lv_label_class))continue; /* dial captions sit on their dial */
  if(a.y1>(int)height-50)continue; /* tabs */
  for(j=0;j<lv_obj_get_child_cnt(o);j++){
   lv_obj_get_coords(lv_obj_get_child(o,(int)j),&b); assert(b.x1>=a.x1 && b.x2<=a.x2+1 && b.y1>=a.y1 && b.y2<=a.y2+1); /* accents run under the border */
  }
  for(j=0;j<i;j++){
   lv_obj_t *q=lv_obj_get_child(screen,(int)j);if(lv_obj_check_type(q,&lv_label_class))continue;
   lv_obj_get_coords(q,&b);assert(!_lv_area_intersect(&x,&a,&b));
  }
 }
}
/* Driving page of every bundled engine in the four layouts. */
static void engines_drive(lv_disp_t *display,N57Ui *ui){
 static N57Profile p;static N57Model m;unsigned i,k,l,shown=0;(void)engine_select;(void)engine_ident_profile;
 for(i=0;i<sizeof engines/sizeof engines[0];i++){
  const EngineDef *e=engines+i;unsigned ids[N57_DRIVE_SLOTS],count,j;N57Mask all;char name[128];unsigned long hash[N57_LAYOUTS];
  for(j=0;j<i;j++)if(!strcmp(engines[j].name,e->name))break;
  if(j<i)continue;
  assert(!n57_profile_builtin(e->definition,&p) && p.count);
  n57_init(&m,0);n57_available(&m,engine_signals(&p,e));m.live_only=1;
  snprintf(m.identity,sizeof m.identity,"%s / %s",e->diesel?"DDE":"DME",e->name);
  if(!n57_visible(&m,N57_DRIVE)){printf("no Driving page: %s\n",e->name);continue;}
  m.page=N57_DRIVE;count=n57_drive_signals(&m,ids);assert(count);
  for(k=0;k<N57_SIGNALS;k++){
   const N57Definition *d=&n57_definition[k];
   if(m.available&N57_BIT(k))assert(!n57_sample(&m,k,d->min+(d->max-d->min)*0.55,1000,N57_DIAG));
  }
  if((m.available&N57_DRIVE_MASK)==N57_DRIVE_MASK){
   static const unsigned usual[]={N57_RPM,N57_BOOST,N57_POWER,N57_TORQUE,N57_OIL,N57_COOLANT};
   assert(count==6 && !memcmp(ids,usual,sizeof usual));
  }
  all=n57_needed(&m);
  for(k=0;k<count;k++)assert(m.available&N57_BIT(ids[k]) && (ids[k]>=N57_BOOST || all&N57_BIT(ids[k])));
  for(l=0;l<N57_LAYOUTS;l++){
   unsigned drawn=0;unsigned long h=2166136261UL;
   m.layout=l;n57_ui_update(ui,&m,1000);lv_refr_now(display);opaque();fits(ui->screen);
   for(k=0;k<N57_SIGNALS;k++)if(ui->values[k]){
    ++drawn;assert(m.available&N57_BIT(k) && strcmp(lv_label_get_text(ui->values[k]),"--"));
   }
   assert(drawn==(l==3 && count>3?3:count));
   for(k=0;k<width*height*4;k++)h=(h^pixels[k])*16777619UL&0xffffffffUL;
   hash[l]=h;
   /* Up/down must show something else (one signal alone: dial or bar). */
   if(l && count>1)assert(hash[l]!=hash[l-1]);
   if(!l && count<=1)assert(ui->gauge[0]);
   if(!strcmp(e->name,"N62_TUE2") || !strcmp(e->name,"D50M47A") || !strcmp(e->name,"MSS60") || !strcmp(e->name,"ME9K_NG4") || !strcmp(e->name,"MSD85")){
    snprintf(name,sizeof name,"out/preview/partial-%s-%u-%u.ppm",e->name,l,width);image(name);
   }
  }
  ++shown;
 }
 printf("driving: %u engines x %u layouts at %u\n",shown,(unsigned)N57_LAYOUTS,width);assert(shown>=80);
}
/* Pages of the screens file: every widget at usual and smallest sizes. */
static void user_pages(lv_disp_t *display){
 static const char text[]=
  "LIVESCREENS 1\n"
  "page \"Track\"\ngauge rpm 0 0 4 5 min=0 max=5000 z1=3500 z2=4500\ngauge boost 4 0 4 5\nnumber oil 8 0 2 2 color=ff5a5a\n"
  "number coolant 10 0 2 2\nbar power 8 2 4 2\ntext \"My car\" 8 4 4 1\nshift rpm 0 5 12 1 max=5000\n"
  "page \"Trace\"\nchart rpm,boost,oil 0 0 8 6\nnumber torque 8 0 4 3\nbar rail 8 3 4 3 min=0 max=2000\n"
  "page \"Small\"\ngauge coolant 0 0 3 3\ngauge oil 3 0 3 3\nnumber iat 6 0 2 1\nbar maf 8 0 2 1\nshift rpm 6 1 3 1\ntext \"A\" 10 0 1 1\n"
  "chart coolant 6 2 4 2\nnumber regen 0 3 2 1\nnumber power 2 3 2 1\nnumber baro 4 3 2 1\n"
  "stock engine\n";
 static N57Screens s;static N57Model m;static N57Ui ui;unsigned line=0,i,j,step;char name[128];int rc;
 rc=n57_screens_parse(text,sizeof text-1,&s,&line);if(rc)printf("line %u: %s\n",line,n57_screens_error(rc));
 assert(!rc && s.pages==4);
 assert(!n57_ui_init(&ui,(int)width,(int)height));
 n57_init(&m,1);strcpy(m.identity,"DDE / D73N57B0 N57");m.screens=&s;m.page=N57_PAGES;
 for(i=0;i<150;i++){n57_demo(&m,i*1000u);n57_tick(&m,i*1000u);n57_ui_update(&ui,&m,i*1000u);}
 for(i=0;i<3;i++){
  m.page=N57_PAGES+i;n57_ui_update(&ui,&m,149000);lv_refr_now(display);
  snprintf(name,sizeof name,"out/preview/user-%u-%u.ppm",i,width);image(name);
  fits(ui.screen);
  assert(ui.user==&s.page[i] && has_text(ui.screen,"--")==0);
  for(j=0;j<s.page[i].count;j++)if(ui.widget[j].value){
   lv_point_t size;lv_obj_t *o=ui.widget[j].value;
   lv_txt_get_size(&size,lv_label_get_text(o),lv_obj_get_style_text_font(o,0),0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);
   assert(size.x<=lv_obj_get_width(o));
  }
 }
 m.page=N57_PAGES;n57_ui_update(&ui,&m,149000);lv_refr_now(display);
 assert(ui.widget[0].needle->opa==LV_OPA_COVER && ui.widget[6].lit);
 sent=presents=0; /* nothing new, nothing painted */
 for(i=0;i<20;i++){n57_ui_update(&ui,&m,149000);lv_refr_now(display);}
 assert(!presents && !sent);
 /* A signal of another engine: -- and no needle. */
 m.demo=0;n57_available(&m,N57_BIT(N57_OIL));n57_ui_update(&ui,&m,900000);lv_refr_now(display);
 assert(ui.widget[0].needle->opa==LV_OPA_TRANSP && !ui.widget[6].lit && !strcmp(lv_label_get_text(ui.widget[0].value),"--"));
 snprintf(name,sizeof name,"out/preview/user-missing-%u.ppm",width);image(name);
 /* The usual pages come back, also from a page of the user. */
 for(step=0;step<3;step++){
  m.screens=step&1?&s:NULL;m.screens_serial++;m.page=step&1?N57_PAGES+1:N57_ENGINE;
  n57_ui_update(&ui,&m,149000);lv_refr_now(display);assert((ui.user!=NULL)==(step&1));
 }
 n57_ui_finish(&ui);
}
int main(int argc,char **argv){
 lv_disp_draw_buf_t buffer;lv_disp_drv_t drv;lv_disp_t *display;lv_color_t *draw;
 N57Ui ui;N57Model m;unsigned i,page;char name[128];
 static const char *names[]={"drive","engine","dpf","charts","diagnosis","settings"};
 assert(!strcmp(cicfw_lvgl_contract(),CICFW_LVGL_CONTRACT));
 width=argc>1?(unsigned)atoi(argv[1]):1280;height=480;
 pixels=calloc(width*height,4);draw=(lv_color_t *)pixels;assert(pixels);
 lv_init();lv_disp_draw_buf_init(&buffer,draw,NULL,width*height);
 lv_disp_drv_init(&drv);drv.hor_res=(lv_coord_t)width;drv.ver_res=(lv_coord_t)height;
 drv.flush_cb=flush;drv.draw_buf=&buffer;drv.direct_mode=1;display=lv_disp_drv_register(&drv);assert(display);
 assert(n57_ui_init(&ui,(int)width,(int)height)==0);
 n57_init(&m,1);strcpy(m.identity,"DDE / D73N57B0 N57");for(i=0;i<150;i++){n57_demo(&m,i*1000u);n57_tick(&m,i*1000u);}
 for(page=0;page<N57_PAGES;page++){
  m.page=page;n57_ui_update(&ui,&m,149000);lv_refr_now(display);
  assert(!strncmp(lv_label_get_text(ui.status),"DEMO",4) && lv_obj_has_flag(ui.status,LV_OBJ_FLAG_HIDDEN)==(page!=N57_DIAG_PAGE));assert(presents);
  if(page==N57_DRIVE)assert(lv_obj_get_style_text_font(ui.values[N57_RPM],0)==&lv_font_montserrat_48);
  if(page==N57_CHARTS){
   unsigned x,y,series_pixels=0;
   assert(lv_obj_get_width(ui.chart)>500 && lv_obj_get_height(ui.chart)>100);
   for(y=140;y<400;y++)for(x=30;x<width-30;x++){
    const unsigned char *p=pixels+(y*width+x)*4;
    if((p[2]==0xff && p[1]==0xb3 && p[0]==0x47) ||
       (p[2]==0x6b && p[1]==0xba && p[0]==0xff) ||
       (p[2]==0x6e && p[1]==0xd6 && p[0]==0xb6))++series_pixels;
   }
   assert(series_pixels>100);
  }
  for(i=0;i<N57_SIGNALS;i++)if(ui.values[i]){
   lv_point_t size;lv_obj_t *o=ui.values[i];
   lv_txt_get_size(&size,lv_label_get_text(o),lv_obj_get_style_text_font(o,0),
     lv_obj_get_style_text_letter_space(o,0),lv_obj_get_style_text_line_space(o,0),LV_COORD_MAX,LV_TEXT_FLAG_NONE);
   assert(size.x<=lv_obj_get_width(o));
  }
  snprintf(name,sizeof name,"out/preview/%s-%u.ppm",names[page],width);image(name);
 }
 {/* Driving presentations */
  static const char *lname[]={"gauges","digital","bars","minimal"};unsigned l;
  m.page=N57_DRIVE;
  for(l=0;l<N57_LAYOUTS;l++){
   m.layout=l;n57_ui_update(&ui,&m,149000);lv_refr_now(display);
   assert(ui.values[N57_RPM] && ui.values[N57_BOOST] && ui.values[N57_POWER]);
   assert(l==0?ui.gauge[0]!=NULL:ui.seg_count>0);
   snprintf(name,sizeof name,"out/preview/drive-%s-%u.ppm",lname[l],width);image(name);
  }
  m.layout=0;assert(n57_key(&m,10,1,1)==N57_CMD_NONE && m.layout==1 && m.page==N57_DRIVE);
  n57_key(&m,9,1,1);n57_key(&m,9,1,1);assert(m.layout==3);m.layout=0;
 }
 engines_drive(display,&ui);
 {/* Petrol: the DPF slot becomes the petrol page */
  N57Model g;n57_init(&g,1);strcpy(g.identity,"DME / MSD80 N53/N54");
  for(i=0;i<20;i++){n57_demo(&g,i*1000u);n57_tick(&g,i*1000u);}
  n57_available(&g,N57_RANGE(N57_RPM,N57_RAIL_TARGET)|N57_BIT(N57_IAT)|N57_BIT(N57_MAF)|N57_PETROL_MASK);
  g.page=N57_DPF;assert(n57_visible(&g,N57_DPF));n57_ui_update(&ui,&g,19000);lv_refr_now(display);
  assert(has_text(ui.screen,"PETROL") && has_text(ui.screen,"LAMBDA BANK 1") && ui.values[N57_WASTEGATE]);
  snprintf(name,sizeof name,"out/preview/petrol-page-%u.ppm",width);image(name);
 }
 m.page=N57_DIAG_PAGE;m.dtc_count=3;strcpy(m.status,"ECU identificada / valores de solo lectura");
 strcpy(m.dtc[0],"4A5E Ausente guardado Calentador cilindro 2");
 strcpy(m.dtc[1],"4A5F Presente guardado Centralita de precalentamiento");
 strcpy(m.dtc[2],"40E9 Ausente guardado EGR - control de posicion");
 n57_ui_update(&ui,&m,149000);lv_refr_now(display);
 assert(has_text(ui.screen,"4A5F Active, stored | Glow plug module"));
 assert(has_text(ui.screen,"40E9 Stored, inactive | EGR - position control"));
 snprintf(name,sizeof name,"out/preview/faults-en-%u.ppm",width);image(name);
 assert(has_text(ui.screen,"4A5E Stored, inactive | Cylinder 2 glow plug"));
 assert(has_text(ui.screen,"Read fault codes"));
 m.spanish=1;n57_ui_update(&ui,&m,149000);
 assert(has_text(ui.screen,m.dtc[0]));lv_refr_now(display);
 snprintf(name,sizeof name,"out/preview/faults-es-%u.ppm",width);image(name);
 m.spanish=0;m.opened_fault=3;m.freeze_count=4;
 strcpy(m.freeze[0],m.dtc[2]);strcpy(m.freeze[1],"Valvula demasiado abierta");
 strcpy(m.freeze[2],"Testigo no | 3 veces | 120000 km");strcpy(m.freeze[3],"EGR posicion real  55.00 %");
 n57_ui_update(&ui,&m,149000);
 assert(has_text(ui.screen,"Valve too far open"));
 assert(has_text(ui.screen,"Warning lamp off | 3 occurrences | 120000 km"));
 assert(has_text(ui.screen,"Actual EGR position  55.00 %"));
 m.opened_fault=0;
 m.page=N57_DPF;n57_sample(&m,N57_REGEN,1,149000,N57_DEMO);
 n57_ui_update(&ui,&m,149000);lv_refr_now(display);assert(has_text(ui.screen,"Active"));
 m.spanish=1;n57_ui_update(&ui,&m,149000);assert(has_text(ui.screen,"Activa"));
 snprintf(name,sizeof name,"out/preview/dpf-active-%u.ppm",width);image(name);
 n57_sample(&m,N57_REGEN,0,149000,N57_DEMO);n57_ui_update(&ui,&m,149000);
 assert(has_text(ui.screen,"Inactiva"));
 m.spanish=0;strcpy(m.identity,"DME / MSD80 N53/N54");
 n57_available(&m,N57_BIT(N57_RPM)|N57_BIT(N57_COOLANT)|N57_BIT(N57_OIL)|N57_BIT(N57_MAP)|
    N57_BIT(N57_BARO)|N57_BIT(N57_TORQUE)|N57_BIT(N57_BOOST_TARGET)|N57_BIT(N57_RAIL)|
    N57_BIT(N57_IAT)|N57_BIT(N57_MAF));
 n57_sample(&m,N57_RAIL,132,149000,N57_DEMO);
 m.page=N57_ENGINE;n57_ui_update(&ui,&m,149000);lv_refr_now(display);
 assert(!has_text(ui.screen,"DPF") && !ui.values[N57_CORR1]);
 snprintf(name,sizeof name,"out/preview/petrol-%u.ppm",width);image(name);
 n57_init(&m,0);m.spanish=1;n57_sample(&m,N57_RPM,3000,0,N57_DIAG);
 n57_ui_update(&ui,&m,0);lv_refr_now(display);assert(has_text(ui.screen,"3000"));
 assert(ui.needle[0]->opa==LV_OPA_COVER);
 n57_ui_update(&ui,&m,3u*n57_definition[N57_RPM].ttl);lv_refr_now(display);assert(has_text(ui.screen,"--"));
 assert(ui.needle[0]->opa==LV_OPA_TRANSP);
 snprintf(name,sizeof name,"out/preview/missing-%u.ppm",width);image(name);
 n57_available(&m,N57_BIT(N57_RPM)|N57_BIT(N57_IAT));
 n57_ui_update(&ui,&m,0);assert(!has_text(ui.screen,"DPF"));
 assert(ui.values[N57_RPM] && !ui.values[N57_BOOST]);
 m.page=N57_ENGINE;n57_ui_update(&ui,&m,0);
 assert(ui.values[N57_IAT] && !ui.values[N57_CORR6]);
 m.page=N57_CHARTS;n57_available(&m,N57_BIT(N57_RPM));
 n57_ui_update(&ui,&m,0);assert(ui.series[0] && !ui.series[1] && !ui.series[2]);
 {/* Idle screens send nothing; a changed value sends only its own area. */
  N57Ui quiet;unsigned known;
  for(known=0;known<2;known++){
   assert(n57_ui_init(&quiet,(int)width,(int)height)==0);
   n57_init(&m,0);n57_available(&m,known?N57_BIT(N57_RPM)|N57_BIT(N57_COOLANT)|N57_BIT(N57_OIL):0);m.live_only=1;
   if(known){m.page=N57_DRIVE;n57_sample(&m,N57_RPM,2400,1000,N57_DIAG);} /* the first value shows the needle: whole dial */
   n57_ui_update(&quiet,&m,1000);lv_refr_now(display);sent=presents=0;
   for(i=0;i<20;i++){n57_ui_update(&quiet,&m,1000+i*33u);lv_refr_now(display);}
   assert(!presents && !sent);
   if(known)n57_sample(&m,N57_RPM,2500,2000,N57_DIAG);else strcpy(m.status,"Identificando ECU / FA");
   n57_ui_update(&quiet,&m,2000);lv_refr_now(display);
   assert(presents==1 && sent && sent<(unsigned long)width*height/8);
   n57_ui_finish(&quiet);
  }
 }
 {/* As the renderer starts: a new screen with no ECU identified yet, then identified and lost again. */
  N57Ui fresh;unsigned es,stage,l;
  static const N57Mask masks[]={0,N57_BIT(N57_RPM)|N57_BIT(N57_COOLANT),0};
  for(es=0;es<2;es++)for(page=0;page<N57_PAGES;page++){
   assert(n57_ui_init(&fresh,(int)width,(int)height)==0);
   n57_init(&m,0);n57_available(&m,0);m.live_only=1;m.spanish=es;
   if(page)m.page=page;             /* page 0: whatever page the model starts on */
   strcpy(m.status,"Identificando ECU");
   for(stage=0;stage<3;stage++)for(l=0;l<N57_LAYOUTS;l++){
    n57_available(&m,masks[stage]);m.layout=l;if(page)m.page=page;
    n57_ui_update(&fresh,&m,1000);lv_refr_now(display);
    assert(fresh.status && lv_obj_get_screen(fresh.status)==fresh.screen);
    assert(has_text(fresh.screen,es?"Identificando ECU":"Identifying ECU"));
   }
   if(!page && es==0){snprintf(name,sizeof name,"out/preview/start-%u.ppm",width);image(name);}
   n57_ui_finish(&fresh);
  }
 }
 user_pages(display);
 n57_ui_finish(&ui);lv_disp_remove(display);free(pixels);
 puts("ui: real LVGL, six views, demo label, current/stale data, bounds OK");return 0;
}
