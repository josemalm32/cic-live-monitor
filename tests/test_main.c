/* The app as CFW runs it: menu, BMW pages, graphic view and engine session, with a fake collector and screen. */
#include "n57/link.h"
#include "n57/ui.h"
#include <cicfw/app.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint32_t now=1000;
uint32_t cfw_time_ms(void){return now;}
void cfw_lock(void){}
void cfw_unlock(void){}
void cfw_log(const char *f,...){(void)f;}
static CfwJobFn work,done;static unsigned jobs;
int cfw_job(CfwJobFn w,CfwJobFn d,void *a){(void)a;work=w;done=d;++jobs;return 0;}
int cfw_job_cancelled(void){return 0;}
void n57_collect(void *a){(void)a;}
static char settings[256];static unsigned saves;
long cfw_file_size(int w,const char *n){(void)w;(void)n;return -1;}
long cfw_file_read(int w,const char *n,uint32_t o,void *b,uint32_t s)
{(void)w;(void)n;(void)o;if(!settings[0])return -1;strncpy(b,settings,s);return (long)strlen(settings);}
int cfw_file_write(int w,const char *n,const void *b,uint32_t s)
{assert(w==CFW_DATA && !strcmp(n,"settings.ini"));memcpy(settings,b,s);settings[s]=0;++saves;return 0;}
int cfw_file_append(int w,const char *n,const void *b,uint32_t s){(void)w;(void)n;(void)b;(void)s;return -1;}
int cfw_file_remove(int w,const char *n){(void)w;(void)n;return -1;}
static char row[32][64],title[64];static unsigned rows,sent,marked,own_back,screens,sets,checked;static int full=-1;
static uint32_t features;
uint32_t cfw_hmi_features(void){return features;}
void cfw_hmi_own_back(int on){own_back=(unsigned)on;}
int cfw_hmi_rows(const char *const *r,unsigned n){unsigned i;++sent;rows=n;marked=0;for(i=0;i<n;i++)strcpy(row[i],r[i]);return 0;}
int cfw_hmi_form(const CicFwHmiRowV1 *r,unsigned n){unsigned i;++sent;rows=n;marked=1;for(i=0;i<n;i++)strcpy(row[i],r[i].text);return 0;}
int cfw_hmi_screen(const CicFwHmiScreenV1 *s){++screens;strcpy(title,s->title);return 0;}
int cfw_hmi_options(const CicFwHmiOptionsV1 *o){++sets;checked=o->checked;return 0;}
int cfw_hmi_fullscreen(int on){full=on;return 0;}
/* the graphic view is tested in test_ui.c */
static lv_disp_drv_t driver;static lv_disp_t display={.driver=&driver};static unsigned drawn;static N57Model seen;
lv_disp_t *lv_disp_get_default(void){return &display;}
void lv_timer_set_period(lv_timer_t *t,uint32_t p){(void)t;(void)p;}
int n57_ui_init(N57Ui *u,int w,int h){(void)w;(void)h;u->ease=1;return 0;}
void n57_ui_update(N57Ui *u,const N57Model *m,uint32_t t){(void)u;(void)t;++drawn;seen=*m;}
void n57_ui_fps(N57Ui *u,unsigned t){(void)u;(void)t;}

static const CfwApp *a;static char asked[N57_WIRE_MAX];
static void run(unsigned ms)
{
 char p[N57_WIRE_MAX];
 while(ms>=20){now+=20;ms-=20;a->tick(20);while(n57_link_recv(N57_TO_COLLECTOR,p))strcpy(asked,p);}
}
static void end_job(void){assert(!n57_collect_wanted());done(0);}
static int press(unsigned k){CicFwKeyEventV1 e;e.struct_size=sizeof e;e.key=k;e.steps=1;e.pressed=1;return a->key(&e);}
int main(void)
{
 unsigned n;
 a=cfw_app_query();assert(!a->start());
 assert(rows==1 && !strcmp(row[0],"Graphic view"));
 features=CICFW_HOST_CAP_HMI_SCREEN;a->language(4);
 assert(rows==6 && !strcmp(row[0],"Vista gr\xc3\xa1""fica"));
 a->language(2);assert(!strcmp(row[1],"Driving") && !strcmp(row[3],"DPF / Petrol") && !strcmp(row[5],"Settings"));
 a->select(6);a->select(-1);assert(!screens && !jobs); /* nothing is asked before a view opens */
 /* A page starts the engine session and follows its values. */
 a->select(1);assert(screens==1 && !strcmp(title,"Driving") && jobs==1 && n57_collect_wanted());
 assert(!strcmp(row[0],"Identifying ECU"));
 run(40);assert(!strncmp(asked,"N57/1 PAGE 0 ",13));
 n57_link_send(N57_TO_VIEW,"N57/1 CAP fffff 0 0 DDE / test");
 n57_link_send(N57_TO_VIEW,"N57/1 T ECU identificada / valores de solo lectura");
 {char p[80];snprintf(p,sizeof p,"N57/1 P 1500 200 %lu 1",(unsigned long)now);n57_link_send(N57_TO_VIEW,p);}
 run(600);assert(!strcmp(row[0],"RPM: 1500 rpm") && !own_back);
 n=sent;run(600);assert(sent==n); /* rows go out only when they change */
 /* Covered (camera): nothing is read. Uncovered: the same page and session. */
 a->hmi(CFW_HMI_HIDDEN);run(320);assert(!strcmp(asked,"N57/1 PAGE 5 0 0"));
 a->hmi(CFW_HMI_SHOWN);run(320);assert(!strncmp(asked,"N57/1 PAGE 0 ",13) && strcmp(asked+13,"0 0") && jobs==1);
 /* Back to the list, another page within 20 s: still the same session. */
 a->hmi(CFW_HMI_LIST);assert(!strcmp(row[0],"Graphic view") && rows==6);
 run(10000);a->select(5);assert(!strcmp(title,"Settings") && marked && jobs==1 && sets==2);
 n=saves;a->select(1);assert(saves==n+1 && strstr(settings,"units_cv 0"));
 a->hmi(CICFW_HMI_CHECK);assert(sets==3 && checked);run(40);assert(strstr(asked,"LOG 1") || strstr(asked,"PAGE"));
 a->hmi(CFW_HMI_LIST);run(20100);assert(!n57_collect_wanted());
 /* Asked for again before the collector has ended: it starts over with the settings kept. */
 a->select(2);assert(!strcmp(title,"Engine") || !strcmp(title,"Motor"));assert(jobs==1 && n57_collect_wanted());
 n57_collect_run(0);end_job();assert(jobs==2 && n57_collect_wanted());
 a->hmi(CFW_HMI_LIST);
 /* Graphic view on the same session. */
 a->select(0);assert(full==1);assert(!a->open(0,1280,480));a->visible(1);
 run(100);assert(drawn && !strncmp(asked,"N57/1 PAGE 0 ",13) && jobs==2 && !seen.units_cv);
 assert(press(8)==1 && full==1);press(2);assert(full==1);press(2);assert(full==0); /* detail, then out */
 a->visible(0);a->hmi(CFW_HMI_LIST);n=drawn;run(20100);assert(drawn==n && !n57_collect_wanted());
 end_job();assert(jobs==2);
 a->select(0);a->visible(1);assert(jobs==3);a->stop();assert(!n57_collect_wanted());
 (void)work;
 puts("main: list, BMW pages, covered page, session kept and restarted, settings, graphic view OK");return 0;
}
