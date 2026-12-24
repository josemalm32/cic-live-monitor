/* CFW adapter only: no BMW classes, addresses, rendering or diagnostic I/O. */
#include "cicfw/module.h"
#include "n57/bmw.h"
#include <pthread.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "language.h"
#ifndef N57_MODULE_TEST
#include "n57/ipc.h"
#include "n57/storage.h"
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <signal.h>
#include <errno.h>
#else
#define n57_now() 5000u
#endif
/* Views. Both use the same collector; only one runs at a time. */
#define VIEW_BMW 1u     /* lists of BMW, painted by CFW from rows() */
#define VIEW_GRAPHIC 2u /* renderer process, full screen */
#define BMW_KEEP_MS 20000u /* going back to the menu keeps the engine connected for the next page */
#define BMW_PAINT_MS 500u
typedef struct {
 const CicFwHostV1 *host;
 N57Model nav;
 unsigned spanish,actions,active,desired,visible,running,serial,head,count,generation;
 char dir[384],data[384],gfx[384],status[96],queue[32][96];
 void (*leave_async)(void *);void *host_ctx;
 int (*spawn_logged)(void *,const char *,char *const[]);
 uint32_t select_ms; /* when a row was chosen (grace for the HMI page switch) */
 N57Bmw bmw;N57BmwRow painted[N57_BMW_ROWS]; /* rows on the screen: a selection refers to these */
 unsigned screen,open,save; /* BMW page chosen, and in front now */
 uint32_t closed_ms;
 void (*refresh)(void *);
} Module;
static Module g;
static pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;
/* Called with mutex held: shutdown revokes the host before callbacks expire. */
static void trace_locked(const char *text)
{
 if(g.active && g.host && g.host->log)g.host->log(g.host->ctx,text);
}
/* SDK callback only schedules work; it must never synchronously take the HMI
   runtime lock. shutdown takes this mutex and revokes the loan before returning. */
static void failure(const char *message)
{
 pthread_mutex_lock(&mutex);
 {int bmw=g.desired==VIEW_BMW;
 g.desired=0;g.visible=0;g.running=0;
 snprintf(g.status,sizeof g.status,"%.95s",message);
 snprintf(g.bmw.m.status,sizeof g.bmw.m.status,"%.95s",message);
 trace_locked(message);
 /* A BMW page stays and shows the reason. */
 if(!bmw && g.active && g.leave_async)g.leave_async(g.host_ctx);}
 pthread_mutex_unlock(&mutex);
}
#ifdef N57_MODULE_TEST
unsigned n57_test_queued(void){return g.count;}
unsigned n57_test_mode(void){return g.desired;}
unsigned n57_test_generation(void){return g.generation;}
void n57_test_failure(void){failure("Servicio detenido");}
#endif
#ifndef N57_MODULE_TEST
static int worker_live;
static void stop_child(int pid)
{
 unsigned i;int status;
 if(pid<=0)return;
 if(waitpid(pid,&status,WNOHANG)!=0)return;
 kill(pid,SIGTERM);
 for(i=0;i<20;i++){if(waitpid(pid,&status,WNOHANG)==pid)return;n57_sleep(50);}
 kill(pid,SIGKILL);waitpid(pid,&status,0);
}
static void *worker(void *unused)
{
 unsigned serial=0,mode=0,epoch=0;int render=0,collect=0,fd=-1,status;
 char base[N57_SESSION_MAX+1]="",super[96]="",ui[96]="",ctl[96]="",exe[448],packet[N57_WIRE_MAX];
 uint32_t heartbeat=0,page_ms=0,paint_ms=0;unsigned sent_page=N57_PAGES;int ready=0,owned=0;static N57Model settings;
 int (*spawn_logged)(void *,const char *,char *const[]);
 void *log_ctx;
 (void)unused;
 pthread_mutex_lock(&mutex);spawn_logged=g.spawn_logged;log_ctx=g.host_ctx;pthread_mutex_unlock(&mutex);
 for(;;){
  unsigned desired,active,visible,generation;char dir[384],data[384],gfx[384],parent[24];
  int render_status=0,render_exited=0;
  pthread_mutex_lock(&mutex);active=g.active;desired=g.desired;visible=g.visible;
  generation=g.generation;strcpy(dir,g.dir);strcpy(data,g.data);strcpy(gfx,g.gfx);pthread_mutex_unlock(&mutex);
  if(desired==VIEW_BMW){
   pthread_mutex_lock(&mutex);
   if(!g.open && g.desired==VIEW_BMW && (uint32_t)(n57_now()-g.closed_ms)>=BMW_KEEP_MS)g.desired=0;
   desired=g.desired;pthread_mutex_unlock(&mutex);
  }else if(!visible)desired=0;
  if(!active)desired=0;
  if(render>0)render_exited=waitpid(render,&render_status,WNOHANG)==render;
  if((mode && (mode!=desired || epoch!=generation || (mode==VIEW_GRAPHIC && render<=0))) || render_exited){
   int unexpected=mode && mode==desired && epoch==generation;
   stop_child(render);stop_child(collect);render=collect=0;
   /* Only the CFW provider may reclaim a dead renderer's overlay. */
   snprintf(exe,sizeof exe,"%s/n57-restore",dir);
   if(mode==VIEW_GRAPHIC){char *args[]={exe,gfx,NULL};int rescue=spawn_logged(log_ctx,exe,args);if(rescue>0){
     unsigned i;for(i=0;i<40;i++){if(waitpid(rescue,&status,WNOHANG)==rescue)break;n57_sleep(50);}
     if(i==40)stop_child(rescue);
   }}
   n57_ipc_close(fd,mode==VIEW_BMW?ui:super);fd=-1;
   if(owned){unlink(ui);unlink(ctl);rmdir(base);owned=0;}
   mode=0;ready=0;
   pthread_mutex_lock(&mutex);g.running=0;pthread_mutex_unlock(&mutex);
   if(unexpected && active)failure("Render detenido; volver a abrir");
   continue; /* Never restart from a stale desired snapshot. */
  }
  if(!active)break;
  if(!mode && desired){
   pthread_mutex_lock(&mutex);trace_locked("worker: starting session");pthread_mutex_unlock(&mutex);
   char *arg="--real";
   unsigned attempt;
   pthread_mutex_lock(&mutex);
   if(!g.active || (desired==VIEW_GRAPHIC && !g.visible) || g.desired!=desired || g.generation!=generation){pthread_mutex_unlock(&mutex);continue;}
   pthread_mutex_unlock(&mutex);
   if(mkdir(data,0700)!=0 && errno!=EEXIST){failure("No se pudo crear el directorio de datos");continue;}
   for(attempt=0;attempt<1000;attempt++){
    /* CIC /tmp is /dev/shmem, not a regular filesystem. Session directories
       belong on the same filesystem as CFW's writable per-app data. */
    int size=snprintf(base,sizeof base,"%s/run-%ld-%u",data,(long)getpid(),++serial);
    if(size<0 || (unsigned)size>=sizeof base){errno=ENAMETOOLONG;break;}
    if(!mkdir(base,0700)){owned=1;break;}
    if(errno!=EEXIST)break;
   }
   if(!owned){
    char reason[96];int e=errno;
    snprintf(reason,sizeof reason,"Directorio IPC errno=%d: %.50s",e,strerror(e));
    failure(reason);continue;
   }
   if(owned){
    snprintf(super,sizeof super,"%s/super",base);snprintf(ui,sizeof ui,"%s/ui",base);snprintf(ctl,sizeof ctl,"%s/ctl",base);
    fd=n57_ipc_open(desired==VIEW_BMW?ui:super);
    if(fd<0){char reason[96];int e=errno;snprintf(reason,sizeof reason,"IPC supervisor errno=%d: %.50s",e,strerror(e));failure(reason);}
   }
   if(fd>=0){
    char *collect_args[]={exe,base,data,dir,arg,parent,NULL};
    char *render_args[]={exe,base,data,gfx,arg,parent,NULL};
    int collect_error,render_error;
    snprintf(parent,sizeof parent,"%ld",(long)getpid());
    snprintf(exe,sizeof exe,"%s/n57-collect",dir);collect=spawn_logged(log_ctx,exe,collect_args);
    collect_error=collect<0?errno:0;
    snprintf(exe,sizeof exe,"%s/n57-render",dir);if(desired==VIEW_GRAPHIC)render=spawn_logged(log_ctx,exe,render_args);
    render_error=render<0?errno:0;
    {char note[96];snprintf(note,sizeof note,"spawn collect=%d errno=%d render=%d errno=%d",collect,collect_error,render,render_error);
     pthread_mutex_lock(&mutex);trace_locked(note);pthread_mutex_unlock(&mutex);}
   }
   mode=desired;epoch=generation;heartbeat=n57_now();ready=0;
   pthread_mutex_lock(&mutex);g.running=1;pthread_mutex_unlock(&mutex);
   if(fd>=0 && ((mode==VIEW_GRAPHIC && render<=0) || collect<=0)){
    failure("No se pudieron iniciar los procesos");
   }else if(mode==VIEW_BMW){
    n57_init(&settings,0);snprintf(exe,sizeof exe,"%s/settings.ini",data);n57_settings_load(exe,&settings);
    pthread_mutex_lock(&mutex);
    if(g.generation==generation){
     g.bmw.m.units_cv=settings.units_cv;g.bmw.m.layout=settings.layout;g.bmw.loaded=1;
     memcpy(g.bmw.m.favorites,settings.favorites,sizeof settings.favorites);
     memcpy(g.bmw.m.limits,settings.limits,sizeof settings.limits);
    }
    pthread_mutex_unlock(&mutex);page_ms=paint_ms=n57_now()-BMW_PAINT_MS;sent_page=N57_PAGES;
   }
  }
  if(mode==VIEW_BMW && fd>=0){
   uint32_t now=n57_now();int n,paint=0,save=0;void (*refresh)(void *)=NULL;
   pthread_mutex_lock(&mutex);
   if(g.generation==generation){
    N57Bmw *b=&g.bmw;
    while((n=n57_ipc_recv(fd,packet,sizeof packet))>0){heartbeat=now;n57_client_packet(&b->m,&b->client,packet,(size_t)n);}
    {unsigned page=g.open?b->page:(unsigned)N57_SETTINGS;
    if(page!=sent_page || (uint32_t)(now-page_ms)>=300u){
     /* Nothing is read for a page that is not in front, except a log in progress. */
     snprintf(packet,sizeof packet,"N57/1 PAGE %u %llx %u",page,
              g.open?(unsigned long long)n57_bmw_needed(b):0ull,b->m.secondary);
     if(!n57_ipc_send(fd,ctl,packet)){page_ms=now;sent_page=page;}
    }}
    if(b->client.pending.id && (uint32_t)(now-b->client.pending.sent)>=250u &&
       !n57_ipc_send(fd,ctl,b->client.pending.packet))b->client.pending.sent=now;
    if(g.save){g.save=0;save=1;settings=b->m;}
    if(g.open && (uint32_t)(now-paint_ms)>=BMW_PAINT_MS){
     static N57BmwRow rows[N57_BMW_ROWS];int form;
     n57_bmw_rows(b,rows,now,&form);paint=memcmp(rows,g.painted,sizeof rows)!=0;refresh=g.refresh;paint_ms=now;
    }
   }
   pthread_mutex_unlock(&mutex);
   if(save){
    snprintf(exe,sizeof exe,"%s/settings.ini",data);
    if(n57_settings_save(exe,&settings)){pthread_mutex_lock(&mutex);strcpy(g.bmw.m.status,"No se pudieron guardar ajustes");pthread_mutex_unlock(&mutex);}
   }
   if((collect>0 && waitpid(collect,&status,WNOHANG)==collect) || (uint32_t)(n57_now()-heartbeat)>10000u){
    failure("Servicio sin respuesta; volver a abrir");paint=1;
    pthread_mutex_lock(&mutex);refresh=g.open?g.refresh:NULL;pthread_mutex_unlock(&mutex);
   }
   /* CFW takes its own lock and calls rows(): never with ours held. */
   if(paint && refresh)refresh(log_ctx);
  }else if(mode && fd>=0){
   int n;
   while((n=n57_ipc_recv(fd,packet,sizeof packet))>0){
    if(!strcmp(packet,"N57/1 READY") || !strcmp(packet,"N57/1 ALIVE")){heartbeat=n57_now();ready=1;
     pthread_mutex_lock(&mutex);
     n57_ipc_send(fd,ui,g.spanish?"N57/1 LANG es":"N57/1 LANG en");
     pthread_mutex_unlock(&mutex);}
    else if(!strcmp(packet,"N57/1 OPEN") || !strcmp(packet,"N57/1 CLOSED")){
     pthread_mutex_lock(&mutex);g.nav.detail=0;g.nav.opened_fault=!strcmp(packet,"N57/1 OPEN");pthread_mutex_unlock(&mutex);
    }
    else if(!strcmp(packet,"N57/1 EXIT")){
     failure("Vista cerrada");
    }
   }
   if((uint32_t)(n57_now()-heartbeat)>(ready?8000u:10000u) ||
      (collect>0 && waitpid(collect,&status,WNOHANG)==collect)){
    failure("Servicio sin respuesta; volver a abrir");
   }
   pthread_mutex_lock(&mutex);
   while(g.count && ready){
    if(n57_ipc_send(fd,ui,g.queue[g.head]))break;
    g.head=(g.head+1u)%32u;--g.count;
   }
   pthread_mutex_unlock(&mutex);
  }
  n57_sleep(30);
 }
 pthread_mutex_lock(&mutex);worker_live=0;pthread_mutex_unlock(&mutex);return NULL;
}
#endif
static int available(const CicFwHostV1 *h)
{
 /* Require only the members used here: later SDKs append fields that an older,
    compatible CFW does not provide. */
 return h->struct_size>=offsetof(CicFwHostV1,spawn_logged)+sizeof(h->spawn_logged) &&
  (h->capabilities&(CICFW_HOST_CAP_KEY|CICFW_HOST_CAP_VISIBILITY))==(CICFW_HOST_CAP_KEY|CICFW_HOST_CAP_VISIBILITY) &&
  h->gfx_library && h->gfx_library[0]=='/' && strlen(h->gfx_library)<sizeof g.gfx
#ifndef N57_MODULE_TEST
  && h->request_leave_fullscreen && h->data_dir && h->data_dir[0]=='/' && strlen(h->data_dir)<sizeof g.data
  && h->spawn_logged
#endif
 ;
}
/* CFW 0.8.6 menu entries deliver capabilities after init (car 2026-12-20:
 * init caps=0, select later with caps=7). Take host resources and start the
 * worker on the first moment the capabilities are present. Mutex held. */
static int start_locked(void)
{
 const CicFwHostV1 *host=g.host;
 if(!g.gfx[0] && strlen(host->gfx_library)<sizeof g.gfx)strcpy(g.gfx,host->gfx_library);
#ifndef N57_MODULE_TEST
 if(!g.data[0]){strcpy(g.data,host->data_dir);g.leave_async=host->request_leave_fullscreen;g.host_ctx=host->ctx;g.refresh=host->refresh;g.spawn_logged=host->spawn_logged;}
 if(!worker_live){
  pthread_t thread;pthread_attr_t attr;pthread_attr_init(&attr);pthread_attr_setdetachstate(&attr,PTHREAD_CREATE_DETACHED);
  if(pthread_create(&thread,&attr,worker,NULL)){pthread_attr_destroy(&attr);return -1;}
  pthread_attr_destroy(&attr);worker_live=1;trace_locked("worker thread started");
 }
#endif
 strcpy(g.status,"Listo");
 return 0;
}
static int init(const CicFwHostV1 *host,void **self)
{
 if(!host || host->abi_major!=CICFW_MODULE_ABI_MAJOR ||
    host->struct_size<offsetof(CicFwHostV1,native_app)+sizeof(host->native_app) ||
    !host->dir || strlen(host->dir)>=sizeof g.dir || !host->enter_fullscreen ||
    !host->leave_fullscreen || !host->set_message || !host->log)return -1;
 pthread_mutex_lock(&mutex);
#ifndef N57_MODULE_TEST
 if(worker_live){pthread_mutex_unlock(&mutex);return -1;}
#endif
 memset(&g,0,sizeof g);g.host=host;g.active=1;strcpy(g.dir,host->dir);
 strcpy(g.status,available(host)?"Listo":"Requiere capacidades de CFW 4");
 {char note[96];snprintf(note,sizeof note,"init N57 " N57_VERSION " available=%d caps=%lu host_size=%lu",available(host),
  host->struct_size>=offsetof(CicFwHostV1,capabilities)+sizeof(host->capabilities)?(unsigned long)host->capabilities:0UL,
  (unsigned long)host->struct_size);trace_locked(note);}
 n57_init(&g.nav,0);n57_bmw_reset(&g.bmw);*self=&g;
 if(available(host) && start_locked()){g.active=0;pthread_mutex_unlock(&mutex);return -1;}
 pthread_mutex_unlock(&mutex);return 0;
}
static void shutdown_module(void *self)
{
 (void)self;pthread_mutex_lock(&mutex);g.active=0;g.desired=0;g.visible=0;g.open=0;g.screen=0;
 g.leave_async=NULL;g.refresh=NULL;pthread_mutex_unlock(&mutex);
}
#define HAS(h,f,cap) ((h)->struct_size>=offsetof(CicFwHostV1,f)+sizeof (h)->f && (h)->f && ((h)->capabilities&(cap)))
static const unsigned bmw_page[]={N57_DRIVE,N57_ENGINE,N57_DPF,N57_DIAG_PAGE,N57_SETTINGS};
#define BMW_PAGES (sizeof bmw_page/sizeof *bmw_page)
static int bmw_ready(void){return available(g.host) && HAS(g.host,hmi_screen,CICFW_HOST_CAP_HMI_SCREEN);}
/* The three below: mutex held. */
static void close_locked(void)
{
 if(g.open){g.open=0;g.closed_ms=n57_now();}
}
static void start_bmw_locked(void)
{
 n57_bmw_reset(&g.bmw);strcpy(g.bmw.m.status,"Identificando ECU");
 g.desired=VIEW_BMW;g.save=0;++g.generation;g.head=g.count=0;
}
static int paint_locked(char out[][CICFW_ROW_MAX],int max)
{
 CicFwHmiRowV1 mark[N57_BMW_ROWS];int form,i,n=(int)n57_bmw_rows(&g.bmw,g.painted,n57_now(),&form);
 if(n>max)n=max;
 for(i=0;i<n;i++){
  mark[i].kind=g.painted[i].kind;mark[i].checked=g.painted[i].checked;mark[i].text=g.painted[i].text;
  strcpy(out[i],g.painted[i].text);
 }
 if(form && !(HAS(g.host,hmi_form,CICFW_HOST_CAP_HMI_FORM) && !g.host->hmi_form(g.host->ctx,mark,(uint32_t)n)))
  for(i=0;i<n;i++)if(mark[i].kind)snprintf(out[i],CICFW_ROW_MAX,"%s %.58s",mark[i].checked?"[x]":"[  ]",mark[i].text);
 return n;
}
static int rows(void *self,char out[][CICFW_ROW_MAX],int max)
{
 int n=0;unsigned i;
 (void)self;if(max<2)return 0;
 pthread_mutex_lock(&mutex);
 if(g.screen && g.open)n=paint_locked(out,max);
 else {
  memset(g.painted,0,sizeof g.painted);
  n57_bmw_text(&g.bmw,"Vista grafica",out[n++],CICFW_ROW_MAX);
  if(bmw_ready())for(i=0;i<BMW_PAGES && n+1<max;i++)n57_bmw_text(&g.bmw,n57_bmw_page_name(&g.bmw,bmw_page[i]),out[n++],CICFW_ROW_MAX);
  g.actions=(unsigned)n;
  /* CFW gives the capabilities after init, with the first focus. */
  if(!strcmp(g.status,"Requiere capacidades de CFW 4") && available(g.host))strcpy(g.status,"Listo");
  n57_bmw_text(&g.bmw,g.status,out[n++],CICFW_ROW_MAX);
 }
 pthread_mutex_unlock(&mutex);
 return n;
}
/* Options menu of the page (OPTION key). HMI select/action callbacks only, mutex not held. */
static void options(int log_changed)
{
 char text[3][CICFW_ROW_MAX];CicFwHmiOptionsV1 o;
 if(!HAS(g.host,hmi_options,CICFW_HOST_CAP_HMI_OPTIONS))return;
 memset(&o,0,sizeof o);o.struct_size=sizeof o;
 pthread_mutex_lock(&mutex);
 n57_bmw_text(&g.bmw,"Reiniciar maximos de sesion",text[0],sizeof text[0]);
 n57_bmw_text(&g.bmw,"Exportar registros a USB",text[1],sizeof text[1]);
 n57_bmw_text(&g.bmw,"Registro CSV",text[2],sizeof text[2]);
 o.checked=log_changed?!g.bmw.m.logging:g.bmw.m.logging; /* the collector confirms later */
 pthread_mutex_unlock(&mutex);
 o.entry[0]=text[0];o.entry[1]=text[1];o.check=text[2];
 g.host->hmi_options(g.host->ctx,&o);
}
static int32_t option(uint32_t id)
{
 unsigned action=id==CICFW_HMI_OPTION1?N57_BMW_RESET:id==CICFW_HMI_OPTION2?N57_BMW_EXPORT:
  id==CICFW_HMI_CHECK?N57_BMW_LOG:N57_BMW_NONE;
 if(!action)return 0;
 pthread_mutex_lock(&mutex);n57_bmw_select(&g.bmw,action,0);pthread_mutex_unlock(&mutex);
 if(action==N57_BMW_LOG)options(1);
 return 1;
}
static int open_page(unsigned page)
{
 char title[CICFW_ROW_MAX];CicFwHmiScreenV1 s;int shown;
 pthread_mutex_lock(&mutex);
 if(start_locked()){strcpy(g.status,"No se pudo iniciar el servicio");pthread_mutex_unlock(&mutex);return CICFW_SEL_STAY;}
 n57_bmw_open(&g.bmw,page);
 if(g.desired!=VIEW_BMW)start_bmw_locked();
 g.screen=g.open=1;g.visible=0;g.select_ms=n57_now();
 n57_bmw_text(&g.bmw,n57_bmw_page_name(&g.bmw,page),title,sizeof title);
 trace_locked("select BMW page");
 pthread_mutex_unlock(&mutex);
 options(0);
 memset(&s,0,sizeof s);s.struct_size=sizeof s;s.title=title; /* no label: it would take one row of values */
 shown=!g.host->hmi_screen(g.host->ctx,&s);
 if(!shown){pthread_mutex_lock(&mutex);close_locked();g.screen=0;pthread_mutex_unlock(&mutex);}
 return CICFW_SEL_STAY;
}
static int select_row(void *self,int row)
{
 (void)self;
 if(g.screen && g.open){
  unsigned action;
  if(row<0 || row>=(int)N57_BMW_ROWS)return CICFW_SEL_STAY;
  pthread_mutex_lock(&mutex);
  action=g.painted[row].action;
  if(n57_bmw_select(&g.bmw,action,g.painted[row].arg))g.save=1;
  pthread_mutex_unlock(&mutex);
  if(action==N57_BMW_LOG)options(1);
  return CICFW_SEL_STAY;
 }
 if(row && (row<0 || row>=(int)g.actions))return CICFW_SEL_STAY; /* the status row */
 if(row)return open_page(bmw_page[row-1]);
 if(!available(g.host)){g.host->set_message(g.host->ctx,g.spanish?"Actualizar CFW: faltan graficos, teclas o foco":"Update CFW: missing graphics, keys or focus");return CICFW_SEL_STAY;}
 pthread_mutex_lock(&mutex);
 if(start_locked()){strcpy(g.status,"No se pudo iniciar el servicio");pthread_mutex_unlock(&mutex);return CICFW_SEL_STAY;}
 g.desired=VIEW_GRAPHIC;g.visible=1;g.screen=g.open=0;
 trace_locked("select row=0 mode=2");
 ++g.generation;g.head=g.count=0;
#ifndef N57_MODULE_TEST
 g.select_ms=n57_now();
#endif
 n57_init(&g.nav,0);
 pthread_mutex_unlock(&mutex);g.host->enter_fullscreen(g.host->ctx);return CICFW_SEL_STAY;
}
static int32_t event(void *self,uint32_t kind,uint32_t id,const void *parcel)
{
 int leave=0;(void)self;
 if(kind==CICFW_MOD_EV_DATA_UPDATE && id==238u && parcel && g.host && g.host->parcel_bytes){
  unsigned char b[16];
  int size=g.host->parcel_bytes(g.host->ctx,parcel,b,sizeof b);
  unsigned lang=cic_language(b,size);
  if(lang){
   pthread_mutex_lock(&mutex);
   g.spanish=g.bmw.spanish=lang==4;
   trace_locked(g.spanish?"mmi.language ES":"mmi.language EN");
   pthread_mutex_unlock(&mutex);
  }
  return 1;
 }
 if(kind==CICFW_MOD_EV_BACK_POLICY){
  int back;pthread_mutex_lock(&mutex);back=g.painted[0].action==N57_BMW_BACK;pthread_mutex_unlock(&mutex);
  return back?CICFW_BACK_PROVIDED:0;
 }
 if(kind==CICFW_MOD_EV_ACTION && g.screen)return option(id);
 if((kind==CICFW_MOD_EV_VISIBILITY || kind==CICFW_MOD_EV_FOCUS) && g.screen){
  int show=0;
  pthread_mutex_lock(&mutex);
  if(kind==CICFW_MOD_EV_FOCUS){close_locked();g.screen=0;}
  else if(!id){if((uint32_t)(n57_now()-g.select_ms)>=1000u)close_locked();}
  else if(!g.open){
   g.open=1;show=1;
   if(g.desired!=VIEW_BMW)start_bmw_locked(); /* back after a long time away */
  }
  pthread_mutex_unlock(&mutex);
  if(show)g.host->refresh(g.host->ctx);
  return 1;
 }
 if(kind==CICFW_MOD_EV_VISIBILITY || kind==CICFW_MOD_EV_FOCUS){
  pthread_mutex_lock(&mutex);
  {char note[96];snprintf(note,sizeof note,"event kind=%lu id=%lu mode=%u visible=%u",(unsigned long)kind,(unsigned long)id,g.desired,g.visible);trace_locked(note);}
#ifndef N57_MODULE_TEST
  /* The HMI switch to the module page may report hidden right after select;
     ignore that for 1 s so the renderer still starts (car 2026-12-08: black page). */
  if(kind==CICFW_MOD_EV_VISIBILITY && !id && g.desired && g.visible &&
     (uint32_t)(n57_now()-g.select_ms)<1000u){trace_locked("visibility hidden ignored during startup");pthread_mutex_unlock(&mutex);return 1;}
#endif
  g.visible=kind==CICFW_MOD_EV_VISIBILITY?id!=0:0;
  /* A fresh local connection requires an explicit menu selection. */
  if(!g.visible){++g.generation;g.head=g.count=0;n57_init(&g.nav,0);}
  pthread_mutex_unlock(&mutex);return 1;
 }
 if(kind==CICFW_MOD_EV_KEY && parcel){
  const CicFwKeyEventV1 *key=parcel;
  if(key->struct_size<sizeof *key || key->key!=id || key->pressed>1)return 0;
  pthread_mutex_lock(&mutex);
  if(g.desired==VIEW_GRAPHIC){
   unsigned at=(g.head+g.count)%32u;
   if(key->key==2 && key->pressed && !g.nav.detail && !g.nav.opened_fault){leave=1;g.desired=0;g.visible=0;}
   else if(g.count<32){
    n57_key(&g.nav,key->key,key->steps,key->pressed);
    snprintf(g.queue[at],sizeof g.queue[at],"N57/1 K %u %u %u",key->key,key->steps,key->pressed);++g.count;
   }
  }
  pthread_mutex_unlock(&mutex);
  if(leave)g.host->leave_fullscreen(g.host->ctx);
  return 1;
 }
 return 0;
}
static const CicFwModuleV1 descriptor={CICFW_MODULE_ABI_MAJOR,sizeof(CicFwModuleV1),init,shutdown_module,rows,select_row,event};
const CicFwModuleV1 *cicfw_module_query(void){return &descriptor;}
