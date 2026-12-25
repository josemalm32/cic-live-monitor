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
  unsigned long long mask;unsigned bank;int offset=0;
  if(sscanf(packet+10,"%llx %u %n",&mask,&bank,&offset)==2 && bank==m->secondary && offset && packet[10+offset]){
   int first=!m->available && mask;
   snprintf(m->identity,sizeof m->identity,"%.95s",packet+10+offset);
   n57_available(m,(N57Mask)mask);
   return first;
  }
 }
 else if(!strncmp(packet,"N57/1 I ",8)){n57_available(m,0);snprintf(m->identity,sizeof m->identity,"%.95s",packet+8);}
 else if(sscanf(packet,"N57/1 LOGSTATE %u %u",&a,&b)==2){m->logging=a!=0;m->log_error=b!=0;}
 return 0;
}
int n57_client_command(N57Model *m,N57Client *c,int command)
{
 if(n57_command_begin(&c->pending,command==N57_CMD_LOG?N57_OP_LOG:N57_OP_EXPORT,!m->logging)){
  strcpy(m->status,"Operacion anterior pendiente de confirmar");return -1;
 }
 return 0;
}
void n57_client_bank(N57Model *m)
{
 n57_available(m,0);m->selected=7;
 memset(m->sample,0,sizeof m->sample);memset(m->peak_valid,0,sizeof m->peak_valid);
 strcpy(m->identity,"ECU");
}
