#include "n57/ui.h"
#include "n57/ipc.h"
#include "n57/storage.h"
#include "n57/control.h"
#include "cicfw/gfx.h"
#include "cicfw/lvgl.h"
#include <dlfcn.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define N57_FRAME_MS 33u   /* LVGL refresh period */
#define N57_PAINT_MS 33u   /* model -> widgets (needle easing runs at this rate) */
#define N57_LOOP_MS 8u
#define N57_REST_MAX_MS 300u
#define N57_EASE_OFF_MS 40u /* average frame render above this: needles jump */
#define N57_EASE_ON_MS 25u
static volatile sig_atomic_t stopped;
static void stop(int s){(void)s;stopped=1;}
typedef struct {
 const CicFwGfxV1 *api;void *ctx;unsigned char *pixels;unsigned width,height;int error;
 int rect,shown; /* rect: provider has present_rect (CFW >= 0.8.3) */
 unsigned frames,present_ms,present_max;unsigned long pixels_sent; /* perf window */
} Frame;
/* The supervisor closes the app after a silence. A full transfer takes about one second on
   the CIC, so report from inside the drawing as well, not only once per loop. */
static struct {int fd;const char *path;uint32_t sent;} pulse;
static void heartbeat(void)
{
 uint32_t now=n57_now();
 if(!pulse.path || (uint32_t)(now-pulse.sent)<300u)return;
 n57_ipc_send(pulse.fd,pulse.path,"N57/1 ALIVE");pulse.sent=now;
}
static void flush(lv_disp_drv_t *drv,const lv_area_t *a,lv_color_t *c)
{
 Frame *f=drv->user_data;int y=0;unsigned row=(unsigned)(a->x2-a->x1+1);size_t i;
 if(a->x1<0 || a->y1<0 || a->x2>=(int)f->width || a->y2>=(int)f->height)f->error=1;
 if(!f->error){
  /* Direct mode: LVGL already drew into f->pixels (c points into it); no copy. LVGL's
     32-bit blending writes alpha 0xFF on an opaque screen, so only the very first frame
     (calloc'd memory under areas LVGL may not have touched yet) gets an alpha pass. */
  (void)c;(void)row;(void)y;
  if(!f->shown){
   unsigned char *d=f->pixels;size_t n=(size_t)f->width*f->height;
   for(i=0;i<n;i++)d[i*4+3]=0xff;
  }
  if(lv_disp_flush_is_last(drv)){
   int rc=0;uint32_t t0=n57_now(),dt;lv_area_t part[8];unsigned k,parts=n57_ui_dirty(part,8);
   /* In direct mode LVGL reports the whole screen here. A full transfer takes about one
      second on the CIC, so only the areas that changed travel once the overlay is shown. */
   heartbeat();
   if(f->rect && f->shown && parts){
    for(k=0;k<parts && !rc;k++){
     int w=lv_area_get_width(&part[k]),h=lv_area_get_height(&part[k]);
     rc=f->api->present_rect(f->ctx,f->pixels+((unsigned)part[k].y1*f->width+(unsigned)part[k].x1)*4,
                             f->width*4,part[k].x1,part[k].y1,w,h);
     f->pixels_sent+=(unsigned long)w*(unsigned long)h;heartbeat();
    }
   }else {rc=f->api->present(f->ctx,f->pixels,f->width*4);f->pixels_sent+=(unsigned long)f->width*f->height;}
   if(rc)f->error=1;else f->shown=1;
   heartbeat();
   dt=n57_now()-t0;f->frames++;f->present_ms+=dt;if(dt>f->present_max)f->present_max=dt;
  }
 }
 lv_disp_flush_ready(drv);
}
static const CicFwGfxV1 *provider(const char *path,void **library)
{
 CicFwGfxQueryFn query;const CicFwGfxV1 *api;
 if(!path || path[0]!='/')return NULL;
 *library=dlopen(path,RTLD_NOW|RTLD_LOCAL);if(!*library)return NULL;
 query=(CicFwGfxQueryFn)dlsym(*library,CICFW_GFX_QUERY_SYMBOL);if(!query)return NULL;
 api=query();if(!api || api->abi_major!=CICFW_GFX_ABI_MAJOR || api->struct_size<CICFW_GFX_BASE_SIZE ||
               !api->open || !api->present || !api->close || !api->restore)return NULL;
 return api;
}
int main(int argc,char **argv)
{
 void *library=NULL;Frame frame;static N57Model model;N57Ui ui;const CicFwGfxV1 *api;
 lv_disp_draw_buf_t buffer;lv_disp_drv_t driver;lv_disp_t *display=NULL;
 char ui_path[96],ctl[96],super[96],settings[448],packet[N57_WIRE_MAX];
 uint32_t last,now,paint,alive,perf,dtc_generation=0;unsigned cycles=0,render_ms=0,render_max=0,update_ms=0;unsigned freeze_reply=0,language=0;uint32_t begun;N57Pending pending;
 unsigned long parent;char *end;int width=0,height=0,fd=-1,result=1,ui_ready=0;
 memset(&frame,0,sizeof frame);
#ifdef N57_PRODUCTION
 if(argc!=6 || strlen(argv[1])>N57_SESSION_MAX || strlen(argv[2])>380 || strcmp(argv[4],"--real"))return 64;
#else
 if(strcmp(cicfw_lvgl_contract(),CICFW_LVGL_CONTRACT)){
  fprintf(stderr,"Actualizar CFW: LVGL incompatible con N57\n");return 78;
 }
 if(argc==2 && !strcmp(argv[1],"--check-lvgl"))return 0;
 if(argc!=6 || strlen(argv[1])>N57_SESSION_MAX || strlen(argv[2])>380 ||
   (strcmp(argv[4],"--demo") && strcmp(argv[4],"--real") && strcmp(argv[4],"--identify")))return 64;
#endif
 parent=strtoul(argv[5],&end,10);if(!*argv[5] || *end || !parent || parent>0x7fffffffUL)return 64;
 if((unsigned long)getppid()!=parent)return 1;
 fprintf(stderr,"renderer: %s session=%s\n",argv[4],argv[1]);
 memset(&pending,0,sizeof pending);
 signal(SIGTERM,stop);signal(SIGINT,stop);signal(SIGHUP,stop);signal(SIGPIPE,SIG_IGN);
 snprintf(ui_path,sizeof ui_path,"%s/ui",argv[1]);snprintf(ctl,sizeof ctl,"%s/ctl",argv[1]);
 snprintf(super,sizeof super,"%s/super",argv[1]);snprintf(settings,sizeof settings,"%s/settings.ini",argv[2]);
 fd=n57_ipc_open(ui_path);if(fd<0){perror("renderer: abrir IPC");goto finish;}
 api=provider(argv[3],&library);if(!api){fprintf(stderr,"CFW graphics SDK unavailable\n");goto finish;}
 if(api->open(&frame.ctx,&width,&height)){fprintf(stderr,"CFW overlay unavailable\n");goto finish;}
 fprintf(stderr,"renderer: overlay %dx%d\n",width,height);
 frame.api=api;
 frame.rect=api->struct_size>=CICFW_GFX_RECT_SIZE && api->present_rect;
 if(width<640 || height<400 || width>2048 || height>1024 || sizeof(lv_color_t)!=4)goto finish;
 frame.width=(unsigned)width;frame.height=(unsigned)height;
 frame.pixels=calloc((size_t)width*(unsigned)height,4);
 if(!frame.pixels)goto finish;
 lv_init();lv_disp_draw_buf_init(&buffer,frame.pixels,NULL,(unsigned)width*(unsigned)height);
 lv_disp_drv_init(&driver);driver.hor_res=width;driver.ver_res=height;
 driver.flush_cb=flush;driver.user_data=&frame;driver.draw_buf=&buffer;
 driver.direct_mode=1; /* render straight into the presented frame */
 display=lv_disp_drv_register(&driver);if(!display)goto finish;
 /* SDK lv_conf refreshes every 66 ms (15 fps cap): drive the overlay at 30 fps. */
 if(display->refr_timer)lv_timer_set_period(display->refr_timer,N57_FRAME_MS);
 if(n57_ui_init(&ui,width,height))goto finish;
 ui_ready=1;
#ifdef N57_PRODUCTION
 n57_init(&model,0);n57_settings_load(settings,&model);
#else
 n57_init(&model,!strcmp(argv[4],"--demo"));n57_settings_load(settings,&model);
 if(!strcmp(argv[4],"--identify"))model.page=N57_DIAG_PAGE;
#endif
 if(!model.demo){n57_available(&model,0);model.live_only=1;}
 last=paint=alive=perf=n57_now();n57_ipc_send(fd,super,"N57/1 READY");result=0;
 pulse.fd=fd;pulse.path=super;pulse.sent=last;begun=last;
 while(!stopped && !frame.error && (unsigned long)getppid()==parent){
  int n;unsigned rest=N57_LOOP_MS;now=n57_now();
  while((n=n57_ipc_recv(fd,packet,sizeof packet))>0){
   unsigned key,steps,pressed;int used=0;
   if(!strcmp(packet,"N57/1 LANG es"))model.spanish=language=1;
   else if(!strcmp(packet,"N57/1 LANG en")){model.spanish=0;language=1;}
   else if(n57_wire_is_value(packet))n57_wire_read(&model,packet,(size_t)n);
   else if(sscanf(packet,"N57/1 K %u %u %u %n",&key,&steps,&pressed,&used)==3 && used && !packet[used]){
    unsigned previous=model.secondary;
    int command=n57_key(&model,key,steps,pressed);
    if(previous!=model.secondary){
     n57_available(&model,0);model.selected=7;model.live_only=1;
     memset(model.sample,0,sizeof model.sample);memset(model.peak_valid,0,sizeof model.peak_valid);
     model.dtc_count=model.fault_index=model.freeze_count=0;
     strcpy(model.identity,"ECU");
    }
    if(command==N57_CMD_EXIT){n57_ipc_send(fd,super,"N57/1 EXIT");stopped=1;}
    else if(command==N57_CMD_DTC || command==N57_CMD_LOG || command==N57_CMD_EXPORT){
     unsigned op=command==N57_CMD_DTC?N57_OP_DTC:(command==N57_CMD_LOG?N57_OP_LOG:N57_OP_EXPORT);
     if(op==N57_OP_DTC && model.fault_index){
      unsigned code;
      if(sscanf(model.dtc[model.fault_index-1],"%4x",&code)!=1 || model.dtc[model.fault_index-1][4]!=' '){
       model.fault_index=0;continue;
      }
     }
     if(n57_command_begin(&pending,op,op==N57_OP_DTC?model.fault_index:!model.logging))strcpy(model.status,"Operacion anterior pendiente de confirmar");
     else if(op==N57_OP_DTC){
      dtc_generation=pending.id;freeze_reply=model.opened_fault=model.fault_index;
      model.scroll=model.freeze_count=0;memset(model.freeze,0,sizeof model.freeze);
      if(!freeze_reply){model.dtc_count=0;memset(model.dtc,0,sizeof model.dtc);}
     }
    }
    n57_ipc_send(fd,super,(model.opened_fault || model.detail)?"N57/1 OPEN":"N57/1 CLOSED");
    snprintf(packet,sizeof packet,"N57/1 PAGE %u %llx %u",model.page,(unsigned long long)n57_needed(&model),model.secondary);n57_ipc_send(fd,ctl,packet);
    if(n57_settings_save(settings,&model))strcpy(model.status,"No se pudieron guardar ajustes");
   }else if(!strncmp(packet,"N57/1 A ",8))n57_command_ack(&pending,packet);
   else if(!strncmp(packet,"N57/1 T ",8))snprintf(model.status,sizeof model.status,"%.95s",packet+8);
   else if(!strncmp(packet,"N57/1 CAP ",10)){
    unsigned long long mask;unsigned bank,live_only;int offset=0;
    if(sscanf(packet+10,"%llx %u %u %n",&mask,&bank,&live_only,&offset)==3 && bank==model.secondary && offset && packet[10+offset]){
     int first=!model.available && mask && model.page==N57_DIAG_PAGE;
     snprintf(model.identity,sizeof model.identity,"%.95s",packet+10+offset);
     model.live_only=live_only;
     if(first)model.page=(mask & N57_DRIVE_MASK)?N57_DRIVE:N57_ENGINE;
     n57_available(&model,(N57Mask)mask);
    }
   }
   else if(!strncmp(packet,"N57/1 I ",8)){model.live_only=1;n57_available(&model,0);snprintf(model.identity,sizeof model.identity,"%.95s",packet+8);}
   else if(!strncmp(packet,"N57/1 D ",8)){
    unsigned long gen;unsigned at,total;int used=0;
    if(sscanf(packet,"N57/1 D %lu %u %u %n",&gen,&at,&total,&used)==3 && used && gen<=0xffffffffUL &&
       gen==dtc_generation && at<total && total<=(freeze_reply?32u:170u)){
     if(freeze_reply)model.freeze_count=total;
     else model.dtc_count=total;
     snprintf(freeze_reply?model.freeze[at]:model.dtc[at],64,"%.63s",packet+used);
    }
   }else if(sscanf(packet,"N57/1 LOGSTATE %u %u",&key,&steps)==2){model.logging=key!=0;model.log_error=steps!=0;}
  }
  /* The language arrives right after READY: drawing before it would cost a second full screen. */
  if(!language && (uint32_t)(now-begun)<400u){n57_sleep(N57_LOOP_MS);continue;}
  n57_tick(&model,now);lv_tick_inc((uint32_t)(now-last));last=now;
  if(pending.id && (uint32_t)(now-pending.sent)>=250u){
   if(!n57_ipc_send(fd,ctl,pending.packet))pending.sent=now;
  }
  if(ui_ready && (uint32_t)(now-paint)>=N57_PAINT_MS){
   uint32_t t0=n57_now();n57_ui_update(&ui,&model,now);update_ms+=n57_now()-t0;paint=now;
  }
  {uint32_t t0=n57_now(),dt;unsigned before=frame.frames;lv_timer_handler();dt=n57_now()-t0;
   if(frame.frames!=before){cycles++;render_ms+=dt;if(dt>render_max)render_max=dt;}
   /* Leave at least half of the CPU to the CIC: its diagnosis service stops answering otherwise. */
   if(dt>rest)rest=dt>N57_REST_MAX_MS?N57_REST_MAX_MS:dt;}
  if((uint32_t)(now-perf)>=5000u){
   unsigned span=(unsigned)(now-perf),f=frame.frames;
   /* render_* includes present_*: LVGL calls flush inside lv_timer_handler. */
   fprintf(stderr,"[%lu] perf: fps=%u.%u frames=%u render_avg=%u render_max=%u present_avg=%u present_max=%u update_total=%u kpx_per_frame=%lu\n",
    (unsigned long)now,f*1000u/span,(f*10000u/span)%10u,f,cycles?render_ms/cycles:0,render_max,
    f?frame.present_ms/f:0,frame.present_max,update_ms,f?frame.pixels_sent/f/1000u:0);
   if(ui_ready){
    unsigned avg=cycles?render_ms/cycles:0,ease=ui.ease;
    n57_ui_fps(&ui,f*10000u/span);
    /* Gliding needles repaint the gauges every frame: drop them while frames are slow. */
    if(avg>N57_EASE_OFF_MS)ui.ease=0;else if(avg<N57_EASE_ON_MS)ui.ease=1;
    if(ease!=ui.ease)fprintf(stderr,"[%lu] perf: needle easing %s (render_avg=%u ms)\n",(unsigned long)now,ui.ease?"on":"off",avg);
   }
   frame.frames=frame.present_ms=frame.present_max=0;frame.pixels_sent=0;cycles=render_ms=render_max=update_ms=0;perf=now;
  }
  if((uint32_t)(now-alive)>=300u){
   snprintf(packet,sizeof packet,"N57/1 PAGE %u %llx %u",model.page,(unsigned long long)n57_needed(&model),model.secondary);n57_ipc_send(fd,ctl,packet);alive=now;
  }
  heartbeat();n57_sleep(rest);
 }
 if(frame.error)result=1;
finish:
 if(ui_ready)n57_ui_finish(&ui);
 if(display)lv_disp_remove(display);
 if(frame.api && frame.ctx && frame.api->close(frame.ctx))result=1;
 free(frame.pixels);if(library)dlclose(library);
 fprintf(stderr,"renderer: exit %s result=%d shown=%d error=%d\n",argv[4],result,frame.shown,frame.error);
 n57_ipc_close(fd,ui_path);return result;
}
