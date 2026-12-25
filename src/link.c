#include "n57/link.h"
#include <cicfw/app.h>
#include <string.h>
#define SLOTS 64u
static struct {char packet[SLOTS][N57_WIRE_MAX];unsigned head,count;} queue[2];
static int wanted;
int n57_link_send(int to,const char *packet)
{
 int rc=-1;size_t n=strlen(packet);
 if(!n || n>=N57_WIRE_MAX)return -1;
 cfw_lock();
 if(queue[to].count<SLOTS){
  memcpy(queue[to].packet[(queue[to].head+queue[to].count++)%SLOTS],packet,n+1u);rc=0;
 }
 cfw_unlock();
 return rc;
}
int n57_link_recv(int to,char packet[N57_WIRE_MAX])
{
 int n=0;
 cfw_lock();
 if(queue[to].count){
  strcpy(packet,queue[to].packet[queue[to].head]);n=(int)strlen(packet);
  queue[to].head=(queue[to].head+1u)%SLOTS;--queue[to].count;
 }
 cfw_unlock();
 return n;
}
void n57_link_clear(void)
{
 cfw_lock();queue[0].count=queue[1].count=0;cfw_unlock();
}
void n57_collect_run(int on){cfw_lock();wanted=on;cfw_unlock();}
int n57_collect_wanted(void){int on;cfw_lock();on=wanted;cfw_unlock();return on && !cfw_job_cancelled();}
