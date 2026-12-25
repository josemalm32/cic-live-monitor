#include "n57/diag.h"
#include "profile_file.h"
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include "../src/freeze.h"
int n57_session_query(N57Session *s,const unsigned char *req,unsigned n,const unsigned char *pre,unsigned pn,N57Response *r)
{
 assert(n57_request_allowed(req,n,pre,pn));
 return -1;
}
int main(int argc,char **argv)
{
 static N57Model m;
 N57Response r;
 N57Profile p;
 char err[128];
 unsigned i;
 unsigned char q[]={0x17,0x4a,0x5e},a[]={0x57,1,0x4a,0x5e};
 assert(n57_request_allowed(q,3,a,4));
 a[3]++;assert(!n57_request_allowed(q,3,a,4));
 m.page=N57_DIAG_PAGE;m.dtc_count=15;
 n57_key(&m,13,12,1);assert(m.fault_index==12);
 m.opened_fault=12;m.freeze_count=25;
 n57_key(&m,13,24,1);assert(m.scroll==24);
 n57_key(&m,2,1,1);assert(!m.opened_fault && m.fault_index==12);
 if(argc==3){
  if(n57_profile_load(argv[2],&p,err,sizeof err)){puts(err);return 1;}
  assert(matching_dde(&p) && p.verified && p.dtc.prefix_size==1);
 }
 if(argc<2)return 0;
 r.size=n57_hex(argv[1],r.bytes,sizeof r.bytes);
 assert(r.size>=12 && r.size<=sizeof r.bytes);
 decode_freeze(&m,&r);
 for(i=0;i<m.dtc_count;i++)puts(m.dtc[i]);
 r.size--;decode_freeze(&m,&r);
 assert(strstr(m.dtc[m.dtc_count-1],"inesperada"));
 return 0;
}
