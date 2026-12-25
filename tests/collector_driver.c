/* The collector job as a process, for test_linux_runtime.py: n57-collect SESSION DATA APP.
 * Its two queues are datagram sockets SESSION/ctl (commands) and SESSION/ui (what a view gets). The car is the
 * real shared service of CFW. */
#include "fake_cfw.h"
#include "n57/link.h"
#include <cicfw/app.h>
#include "cicfw/diagc.h"
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
static CicFwDiagClient car;
static int answer(int rc,const CicFwDiagReply *r,CfwCarReply *out)
{
 out->size=r->size;out->nrc=r->nrc;out->cached=r->cached;out->age_ms=r->age_ms;memcpy(out->bytes,r->bytes,r->size);return rc;
}
int cfw_car_ready(CfwCarReply *out){CicFwDiagReply r;int rc=cicfw_diagc_ready(&car,&r);return answer(rc,&r,out);}
int cfw_car_query(unsigned ecu,const CfwCarStep *steps,unsigned count,uint32_t age,uint32_t timeout,CfwCarReply *out)
{
 CicFwDiagStep s[CFW_CAR_STEPS_MAX];CicFwDiagReply r;unsigned i;int rc;
 for(i=0;i<count;i++){s[i].bytes=steps[i].bytes;s[i].size=steps[i].size;}
 rc=cicfw_diagc_query(&car,ecu,s,count,age,timeout,&r);return answer(rc,&r,out);
}
static void stop(int s){(void)s;fake_cancelled=1;}
static void *job(void *arg){n57_collect(arg);return 0;}
int main(int argc,char **argv)
{
 struct sockaddr_un ctl,ui;int fd,held=0;pthread_t t;char in[N57_WIRE_MAX],out[N57_WIRE_MAX];
 if(argc!=4)return 64;
 snprintf(fake_folder[CFW_DATA],400,"%s",argv[2]);snprintf(fake_folder[CFW_ASSET],400,"%s",argv[3]);
 memset(&ctl,0,sizeof ctl);ctl.sun_family=AF_UNIX;ui=ctl;
 snprintf(ctl.sun_path,sizeof ctl.sun_path,"%s/ctl",argv[1]);snprintf(ui.sun_path,sizeof ui.sun_path,"%s/ui",argv[1]);
 fd=socket(AF_UNIX,SOCK_DGRAM,0);if(fd<0 || bind(fd,(struct sockaddr*)&ctl,sizeof ctl))return 1;
 signal(SIGTERM,stop);cicfw_diagc_init(&car);car.cancel=(const volatile int*)&fake_cancelled;
 n57_collect_run(1);if(pthread_create(&t,0,job,0))return 1;
 while(!fake_cancelled){
  int n=(int)recv(fd,in,sizeof in-1,MSG_DONTWAIT);
  if(n>0){in[n]=0;n57_link_send(N57_TO_COLLECTOR,in);}
  while(held || (held=n57_link_recv(N57_TO_VIEW,out))>0){
   if(sendto(fd,out,(size_t)held,MSG_DONTWAIT,(struct sockaddr*)&ui,sizeof ui)<0)break;
   held=0;
  }
  usleep(1000);
 }
 pthread_join(t,0);return 0;
}
