#include "cicfw/module.h"
#include "n57/ipc.h"
#include <assert.h>
#include <stdlib.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>
const CicFwModuleV1 *cicfw_module_query(void);
static volatile unsigned returned,async_returned;
static void noop(void *p){(void)p;}
static void leave(void *p){(void)p;++returned;}
static void leave_async(void *p){(void)p;__sync_fetch_and_add(&async_returned,1);}
static int screens;
static int screen(void *p,const CicFwHmiScreenV1 *s){(void)p;assert(s && s->title);++screens;return 0;}
static volatile unsigned repaints;
static void repaint(void *p){(void)p;__sync_fetch_and_add(&repaints,1);}
static void message(void *p,const char *s){(void)p;(void)s;}
static int spawn_logged(void *ctx,const char *path,char *const argv[]){
 pid_t pid;extern char **environ;(void)ctx;
 return posix_spawn(&pid,path,NULL,NULL,argv,environ)?-1:(int)pid;
}
int main(int argc,char **argv){
 CicFwHostV1 *h;const CicFwModuleV1 *m=cicfw_module_query();void *self;
 CicFwKeyEventV1 key;unsigned before;
 if(argc!=4)return 64;h=calloc(1,sizeof *h);assert(h);
 h->abi_major=1;h->struct_size=sizeof *h;h->capabilities=CICFW_HOST_CAP_KEY|CICFW_HOST_CAP_VISIBILITY;
 h->dir=argv[1];h->data_dir=argv[2];h->gfx_library="/test/fake-gfx.so";
 h->refresh=noop;h->enter_fullscreen=noop;h->leave_fullscreen=leave;h->set_message=message;h->log=message;h->request_leave_fullscreen=leave_async;
 h->spawn_logged=spawn_logged;
 if(!strcmp(argv[3],"bmw")){
  char rows[32][CICFW_ROW_MAX];unsigned i;int n;
  h->hmi_screen=screen;h->capabilities|=CICFW_HOST_CAP_HMI_SCREEN;h->refresh=repaint;
  assert(m->init(h,&self)==0);n=m->rows(self,rows,32);assert(n==7 && !strcmp(rows[1],"Driving"));
  m->select(self,1);assert(screens==1);
  for(i=0;i<60;i++){n57_sleep(100);n=m->rows(self,rows,32);if(n && !strcmp(rows[0],"RPM: 1500 rpm"))break;}
  assert(i<60 && repaints);
  m->event(self,CICFW_MOD_EV_VISIBILITY,0,NULL);m->event(self,CICFW_MOD_EV_FOCUS,1,NULL);
  assert(m->rows(self,rows,32)==7);
  m->select(self,2);n=m->rows(self,rows,32);assert(n && strstr(rows[0],"Intake pressure")); n57_sleep(200); /* same session */
  m->shutdown(self);free(h);n57_sleep(1200);puts("supervisor lifecycle OK");return 0;
 }
 assert(m->init(h,&self)==0);m->select(self,0);
 memset(&key,0,sizeof key);key.struct_size=sizeof key;key.key=8;key.steps=1;key.pressed=1;
 if(!strcmp(argv[3],"queue"))m->event(self,CICFW_MOD_EV_KEY,8,&key);
 n57_sleep(350);
 if(!strcmp(argv[3],"focus")){
  /* The pre-existing startup grace ignores a hidden notification during the
     HMI page switch; genuine focus loss after that grace must still restart. */
  m->event(self,CICFW_MOD_EV_VISIBILITY,0,NULL);m->event(self,CICFW_MOD_EV_VISIBILITY,1,NULL);n57_sleep(800);
  m->event(self,CICFW_MOD_EV_VISIBILITY,0,NULL);m->event(self,CICFW_MOD_EV_VISIBILITY,1,NULL);n57_sleep(500);
 }else if(!strcmp(argv[3],"shmem")){
  n57_sleep(350);assert(async_returned==0);
 }else if(!strcmp(argv[3],"queue")){
  key.key=2;m->event(self,CICFW_MOD_EV_KEY,2,&key);assert(!returned);
  m->event(self,CICFW_MOD_EV_KEY,2,&key);assert(returned==1);
 }else {n57_sleep(200);assert(async_returned==1);
  {
   char rows[2][CICFW_ROW_MAX];assert(m->rows(self,rows,2)==2);
   assert(!strcmp(rows[0],"Graphic view"));
   assert(strstr(rows[1],"Renderer stopped"));
  }
 }
 m->shutdown(self);before=async_returned;free(h);n57_sleep(1200);assert(before==async_returned);
 puts("supervisor lifecycle OK");return 0;
}
