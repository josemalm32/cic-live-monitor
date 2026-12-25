#include "n57/control.h"
#include <stdio.h>
#include <string.h>
int n57_dtc_allowed(int verified,int identified){return verified && identified;}
int n57_command_begin(N57Pending *p,unsigned op,unsigned arg)
{
 if(p->id || op<N57_OP_DTC || op>N57_OP_EXPORT || (op==N57_OP_LOG && arg>1))return -1;
 if(++p->next==0)++p->next;
 p->id=p->next;p->sent=0;
 if(op==N57_OP_LOG)sprintf(p->packet,"N57/1 C %lu LOG %u",(unsigned long)p->id,arg);
 else if(op==N57_OP_DTC && arg)sprintf(p->packet,"N57/1 C %lu FREEZE %u",(unsigned long)p->id,arg);
 else sprintf(p->packet,"N57/1 C %lu %s",(unsigned long)p->id,op==N57_OP_DTC?"DTC":"EXPORT");
 return 0;
}
int n57_command_ack(N57Pending *p,const char *wire)
{
 unsigned long id;int used=0;
 if(sscanf(wire,"N57/1 A %lu %n",&id,&used)!=1 || !used || wire[used] || id!=p->id)return -1;
 p->id=0;return 0;
}
int n57_command_accept(N57Control *c,const char *wire,uint32_t *id,unsigned *op,unsigned *arg)
{
 unsigned long value;char verb[16];int used=0,tail=0;
 if(sscanf(wire,"N57/1 C %lu %15s %n",&value,verb,&used)!=2 || !used || !value || value>0xffffffffUL)return -1;
 *id=(uint32_t)value;*arg=0;
 if(!strcmp(verb,"FREEZE")){
  if(sscanf(wire+used,"%u %n",arg,&tail)!=1 || !tail || wire[used+tail] || !*arg || *arg>170)return -1;
  *op=N57_OP_DTC;
 }else if(!strcmp(verb,"LOG")){
  if(sscanf(wire+used,"%u %n",arg,&tail)!=1 || !tail || wire[used+tail] || *arg>1)return -1;
  *op=N57_OP_LOG;
 }else {
  if(wire[used])return -1;
  if(!strcmp(verb,"DTC"))*op=N57_OP_DTC;
  else if(!strcmp(verb,"EXPORT"))*op=N57_OP_EXPORT;
  else return -1;
 }
 if(*id<=c->last)return 2;
 c->last=*id;return 1;
}
