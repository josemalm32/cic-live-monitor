#include "n57/client.h"
#include <stdio.h>
#include <string.h>
int n57_client_packet(N57Model *m,N57Client *c,const char *packet,size_t bytes)
{
 unsigned a,b;
 if(n57_wire_is_value(packet))n57_wire_read(m,packet,bytes);
 else if(!strncmp(packet,"N57/1 A ",8))n57_command_ack(&c->pending,packet);
 else if(!strncmp(packet,"N57/1 T ",8))snprintf(m->status,sizeof m->status,"%.95s",packet+8);
 else if(!strncmp(packet,"N57/1 CAP ",10)){
  unsigned long long mask;unsigned bank,live_only;int offset=0;
  if(sscanf(packet+10,"%llx %u %u %n",&mask,&bank,&live_only,&offset)==3 && bank==m->secondary && offset && packet[10+offset]){
   int first=!m->available && mask;
   snprintf(m->identity,sizeof m->identity,"%.95s",packet+10+offset);
   m->live_only=live_only;
   {int start=first && m->page==N57_DIAG_PAGE;
   if(start)m->page=N57_SETTINGS; /* always visible */
   n57_available(m,(N57Mask)mask);
   if(start){
    m->page=n57_first_page(m);m->selected=0;
    if(m->page!=N57_DIAG_PAGE && m->available)while(!(m->available>>m->selected&1u))m->selected++;
   }}
   return first;
  }
 }
 else if(!strncmp(packet,"N57/1 I ",8)){m->live_only=1;n57_available(m,0);snprintf(m->identity,sizeof m->identity,"%.95s",packet+8);}
 else if(!strncmp(packet,"N57/1 D ",8)){
  unsigned long gen;unsigned at,total;int used=0;
  if(sscanf(packet,"N57/1 D %lu %u %u %n",&gen,&at,&total,&used)==3 && used && gen<=0xffffffffUL &&
     gen==c->generation && at<total && total<=(c->freeze?32u:170u)){
   if(c->freeze)m->freeze_count=total;
   else m->dtc_count=total;
   snprintf(c->freeze?m->freeze[at]:m->dtc[at],64,"%.63s",packet+used);
  }
 }else if(sscanf(packet,"N57/1 LOGSTATE %u %u",&a,&b)==2){m->logging=a!=0;m->log_error=b!=0;}
 return 0;
}
int n57_client_command(N57Model *m,N57Client *c,int command)
{
 unsigned op=command==N57_CMD_DTC?N57_OP_DTC:(command==N57_CMD_LOG?N57_OP_LOG:N57_OP_EXPORT);
 if(op==N57_OP_DTC && m->fault_index){
  unsigned code;const char *row=m->dtc[m->fault_index-1];
  if(sscanf(row,"%4x",&code)!=1 || row[4]!=' '){m->fault_index=0;return -1;}
 }
 if(n57_command_begin(&c->pending,op,op==N57_OP_DTC?m->fault_index:!m->logging)){
  strcpy(m->status,"Operacion anterior pendiente de confirmar");return -1;
 }
 if(op==N57_OP_DTC){
  c->generation=c->pending.id;c->freeze=m->opened_fault=m->fault_index;
  m->scroll=m->freeze_count=0;memset(m->freeze,0,sizeof m->freeze);
  if(!c->freeze){m->dtc_count=0;memset(m->dtc,0,sizeof m->dtc);}
 }
 return 0;
}
void n57_client_bank(N57Model *m)
{
 n57_available(m,0);m->selected=7;m->live_only=1;
 memset(m->sample,0,sizeof m->sample);memset(m->peak_valid,0,sizeof m->peak_valid);
 m->dtc_count=m->fault_index=m->freeze_count=0;
 strcpy(m->identity,"ECU");
}
