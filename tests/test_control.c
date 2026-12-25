#include "n57/control.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){
 N57Pending p;N57Control c;uint32_t id;unsigned op,arg;
 memset(&p,0,sizeof p);memset(&c,0,sizeof c);
 assert(!n57_dtc_allowed(0,1));assert(!n57_dtc_allowed(1,0));assert(n57_dtc_allowed(1,1));
 assert(n57_command_begin(&p,N57_OP_EXPORT,0)==0);
 assert(n57_command_accept(&c,p.packet,&id,&op,&arg)==1 && op==N57_OP_EXPORT);
 assert(n57_command_accept(&c,p.packet,&id,&op,&arg)==2);
 assert(n57_command_begin(&p,N57_OP_LOG,1)<0);
 assert(n57_command_ack(&p,"N57/1 A 2")<0 && p.id==1);
 assert(n57_command_ack(&p,"N57/1 A 1")==0 && !p.id);
 assert(n57_command_begin(&p,N57_OP_LOG,1)==0);
 assert(n57_command_accept(&c,p.packet,&id,&op,&arg)==1 && op==N57_OP_LOG && arg==1);
 assert(n57_command_accept(&c,"N57/1 C 3 LOG 8",&id,&op,&arg)<0);
 assert(n57_command_accept(&c,"N57/1 C 3 EXPORT junk",&id,&op,&arg)<0);
 assert(n57_command_ack(&p,"N57/1 A 2")==0);
 assert(n57_command_begin(&p,N57_OP_DTC,10)==0);
 assert(n57_command_accept(&c,p.packet,&id,&op,&arg)==1 && op==N57_OP_DTC && arg==10);
 assert(n57_command_accept(&c,"N57/1 C 4 FREEZE 171",&id,&op,&arg)<0);
 puts("control: read-only mode gate, retry identity, deduplication, pending/ack OK");return 0;
}
