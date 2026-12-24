#include <stddef.h>
#include "cicfw/module.h"
#include <assert.h>
#include "n57/link_check.h"
#include <stdio.h>
#include <string.h>
const CicFwModuleV1 *cicfw_module_query(void);
unsigned n57_test_queued(void);
unsigned n57_test_generation(void);
unsigned n57_test_mode(void);
void n57_test_failure(void);
static unsigned enters,leaves;static char message[128];
static void refresh(void *p){(void)p;}
static void enter(void *p){(void)p;++enters;}
static void leave(void *p){(void)p;++leaves;}
static void msg(void *p,const char *s){(void)p;snprintf(message,sizeof message,"%s",s?s:"");}
static CicFwHmiRowV1 marks[32];static unsigned nmarks,screens,options_set,option_checked;static char title[64];
static int screen(void *p,const CicFwHmiScreenV1 *s){(void)p;++screens;snprintf(title,sizeof title,"%s",s->title);return 0;}
static int opts(void *p,const CicFwHmiOptionsV1 *o){(void)p;++options_set;option_checked=o->checked;return 0;}
static int form(void *p,const CicFwHmiRowV1 *r,uint32_t n){(void)p;memcpy(marks,r,n*sizeof *r);nmarks=n;return 0;}
static void logmsg(void *p,const char *s){(void)p;(void)s;}
static int bytes(void *p,const void *parcel,unsigned char *b,unsigned cap){
 (void)p;assert(cap>=6);memcpy(b,parcel,6);return 6;
}
int main(void){
 CicFwHostV1 h;void *self;char rows[8][CICFW_ROW_MAX];const CicFwModuleV1 *m=cicfw_module_query();
 CicFwKeyEventV1 key;
 assert(n57_link_paths("/dev/ipc/ioc/ch3")==1);
 assert(n57_link_paths("fd 9 /dev/ipc/ioc/ch4\n")==2);
 assert(n57_link_paths("fd 3 /dev/ipc/ioc/ch3\nfd 4 /dev/ipc/ioc/ch4\n")==3);
 assert(!n57_link_paths("/dev/ipc/ioc/ch30 /dev/ipc/ioc/ch4x /backup/dev/ipc/ioc/ch3"));
 assert(!n57_link_paths("/dev/ipc/ioc/ch"));
 memset(&h,0,sizeof h);h.abi_major=1;h.struct_size=sizeof h;
 h.refresh=refresh;h.enter_fullscreen=enter;h.leave_fullscreen=leave;h.set_message=msg;h.log=logmsg;
 h.parcel_bytes=bytes;h.dir="/tmp/n57-fixture";h.gfx_library="/mnt/hbdebug/cicfw/libcicfw-gfx.so";
 assert(m->init(&h,&self)==0);assert(m->rows(self,rows,8)==2);
 assert(!strcmp(rows[0],"Graphic view"));
 assert(m->event(self,CICFW_MOD_EV_DATA_UPDATE,238,"\0\1\0\0\0\4"));
 assert(m->rows(self,rows,8)==2);
 assert(!strcmp(rows[0],"Vista gr\xc3\xa1""fica"));assert(m->rows(self,rows,1)==0);
 assert(m->event(self,CICFW_MOD_EV_DATA_UPDATE,238,"\0\1\0\0\0\2"));
 assert(m->rows(self,rows,8)==2 && !strcmp(rows[0],"Graphic view"));
 m->select(self,1);assert(!enters && !n57_test_mode());
 m->select(self,0);assert(!enters && strstr(message,"CFW"));m->shutdown(self);
 h.capabilities=CICFW_HOST_CAP_KEY|CICFW_HOST_CAP_VISIBILITY;
 /* CFW older than the SDK: host ends at spawn_logged, without the later fields. */
 h.struct_size=offsetof(CicFwHostV1,spawn_logged)+sizeof h.spawn_logged;
 assert(m->init(&h,&self)==0);m->select(self,0);assert(enters==1 && n57_test_mode()==2);
 memset(&key,0,sizeof key);key.struct_size=sizeof key;key.key=8;key.pressed=1;key.steps=1;
 m->event(self,CICFW_MOD_EV_KEY,8,&key);
 key.key=2;m->event(self,CICFW_MOD_EV_KEY,2,&key);assert(leaves==0);
 m->event(self,CICFW_MOD_EV_KEY,2,&key);assert(leaves==1);
 key.struct_size=0;m->event(self,CICFW_MOD_EV_KEY,2,&key);assert(leaves==1);
 m->shutdown(self);
 assert(m->init(&h,&self)==0);m->select(self,0);
 key.struct_size=sizeof key;key.key=13;
 {unsigned i;for(i=0;i<32;i++)m->event(self,CICFW_MOD_EV_KEY,13,&key);}
 assert(n57_test_queued()==32);
 key.key=8;m->event(self,CICFW_MOD_EV_KEY,8,&key); /* full queue: PUSH must not change nav */
 key.key=2;m->event(self,CICFW_MOD_EV_KEY,2,&key);assert(leaves==2);
 m->select(self,0);
 {unsigned before=n57_test_generation();m->event(self,CICFW_MOD_EV_VISIBILITY,0,NULL);
  m->event(self,CICFW_MOD_EV_VISIBILITY,1,NULL);assert(n57_test_generation()>before);}
 n57_test_failure();key.key=2;m->event(self,CICFW_MOD_EV_KEY,2,&key);assert(leaves==2);
 m->shutdown(self);
 { /* BMW pages */
  char r[32][CICFW_ROW_MAX];int n,at;unsigned entered=enters;
  h.struct_size=sizeof h;h.hmi_screen=screen;h.hmi_options=opts;h.hmi_form=form;
  h.capabilities|=CICFW_HOST_CAP_HMI_SCREEN|CICFW_HOST_CAP_HMI_OPTIONS|CICFW_HOST_CAP_HMI_FORM;
  assert(m->init(&h,&self)==0);
  assert(m->rows(self,r,32)==7 && !strcmp(r[1],"Driving") && !strcmp(r[3],"DPF / Petrol") && !strcmp(r[4],"Fault codes") && !strcmp(r[5],"Settings"));
  assert(m->rows(self,r,2)==2 && !strcmp(r[1],"Ready"));
  m->rows(self,r,32);m->select(self,6);assert(!screens && !n57_test_mode());
  m->select(self,4);assert(screens==1 && !strcmp(title,"Fault codes") && n57_test_mode()==1 && enters==entered);
  n=m->rows(self,r,32);assert(n==1 && !strcmp(r[0],"Identifying ECU"));
  assert(!m->event(self,CICFW_MOD_EV_BACK_POLICY,1,NULL));
  /* Hidden (reverse gear) and back: the same page; back to the menu: its list. */
  m->event(self,CICFW_MOD_EV_VISIBILITY,1,NULL);assert(m->rows(self,r,32)==1);
  m->event(self,CICFW_MOD_EV_VISIBILITY,0,NULL);m->event(self,CICFW_MOD_EV_FOCUS,1,NULL);
  assert(m->rows(self,r,32)==7 && n57_test_mode()==1); /* the engine stays connected for a while */
  at=(int)n57_test_generation();m->select(self,5);assert(!strcmp(title,"Settings") && (int)n57_test_generation()==at);
  assert(options_set==2 && !option_checked);
  assert(m->event(self,CICFW_MOD_EV_ACTION,CICFW_HMI_CHECK,NULL)==1 && option_checked);
  assert(!m->event(self,CICFW_MOD_EV_ACTION,CICFW_HMI_BUTTON,NULL));
  m->event(self,CICFW_MOD_EV_FOCUS,1,NULL);m->rows(self,r,32);
  m->select(self,0);assert(n57_test_mode()==2 && enters==entered+1);
  n57_test_failure();m->shutdown(self);(void)marks;(void)nmarks;
 }
 puts("module: single Abrir row, detail/back, queue saturation, focus epoch, failed session OK");return 0;
}
