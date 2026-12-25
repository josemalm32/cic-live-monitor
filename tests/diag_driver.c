#include "n57/diag.h"
#include "profile_file.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc,char **argv)
{
 N57Session s;N57Response r;int rc,i;
 static const unsigned char req[]={0x22,0xf1,0x50},pre[]={0x62,0xf1,0x50};
 if(argc==5 && !strcmp(argv[1],"decode")){
  N57Profile p;char err[96];unsigned char b[N57_DIAG_BYTES];double v;unsigned job=(unsigned)atoi(argv[3]);
  int n=n57_hex(argv[4],b,sizeof b);
  if(n<0 || n57_profile_load(argv[2],&p,err,sizeof err))return 3;
  for(i=0;i<(int)p.count;i++)if(p.reads[i].job==job){
   rc=n57_decode(&p.reads[i],b,(unsigned)n,&v);
   if(rc)printf("reject %u\n",p.reads[i].signal);else printf("value %u %.12g\n",p.reads[i].signal,v);
  }
  return 0;
 }
 if(argc!=3)return 64;
 if(!strcmp(argv[1],"validate")){
  N57Profile p;char err[96];rc=n57_profile_load(argv[2],&p,err,sizeof err);
  puts(rc?"profile-invalid":"profile-valid");return rc?3:0;
 }
 n57_session_init(&s);
 if(!strcmp(argv[2],"twice")){
  rc=n57_session_open(&s,(unsigned)atoi(argv[1]),0x12,0xf4);
  for(i=0;!rc && i<2;i++)rc=n57_session_query(&s,req,3,pre,3,&r);
 }else {
  N57Profile p;char err[96];double values[N57_PROFILE_READS];
  rc=n57_profile_load(argv[2],&p,err,sizeof err);
  if(!rc && p.job_count){
   rc=n57_session_open(&s,(unsigned)atoi(argv[1]),p.target,p.tester);
   if(!rc)rc=n57_job_read(&s,&p,0,values,&r);
   if(!rc)for(i=0;i<(int)p.count;i++)printf("value %u %.9g\n",p.reads[i].signal,values[i]);
   if(!rc){
    N57Model m;n57_init(&m,0);
    for(i=0;i<(int)p.count;i++)n57_sample(&m,p.reads[i].signal,values[i],1000,N57_DIAG);
    n57_derive(&m,1000);
    if(n57_valid(&m,N57_POWER,1000))printf("power %.9g\n",m.sample[N57_POWER].value);
   }
  }else if(!rc)rc=-1;
 }
 printf("result %d\n",rc);n57_session_close(&s);return rc<0?3:rc;
}
