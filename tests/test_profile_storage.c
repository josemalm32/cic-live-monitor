#include "n57/diag.h"
#include "n57/storage.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void put(const char *s){FILE *f=fopen("out/host/test.profile","wb");assert(f);fputs(s,f);fclose(f);}
int main(void){
 N57Profile p;char err[96];N57Read r;double value;N57Model m,n;N57Log log;
 unsigned char bytes[]={0x62,0x12,0x34,0x2e,0xe0};unsigned i;
 assert(n57_profile_load("profiles/n57-d73-ident.profile",&p,err,sizeof err)==0);
 assert(p.verified && !p.count && !p.dtc.size);
 assert(n57_profile_load("profiles/candidates/dde.profile",&p,err,sizeof err)==0);
 assert(p.verified && p.match_size==60 && p.count && p.dtc.size);
 assert(n57_profile_load("profiles/candidates/dde-kwp.profile",&p,err,sizeof err)<0);
 put("N57PROFILE 1\nname fixture\ntarget 12\ntester f4\nverified 1\nevidence synthetic-test-only\nidentity 62f150010203\nread 0 221234 621234 3 2 0 0 0.25 0\n");
 assert(n57_profile_load("out/host/test.profile",&p,err,sizeof err)==0);
 assert(p.count==1 && p.reads[0].signal==N57_RPM);
 assert(n57_decode(&p.reads[0],bytes,sizeof bytes,&value)==0 && value==3000);
 r=p.reads[0];r.offset=500;assert(n57_decode(&r,bytes,sizeof bytes,&value)<0);
 r=p.reads[0];r.is_signed=1;r.scale=1;r.signal=N57_CORR1;bytes[3]=0xff;bytes[4]=0xff;
 assert(n57_decode(&r,bytes,sizeof bytes,&value)==0 && value==-1);
 {/* Full throttle: 65535*0.001526=100.007 is 100 %; a real excess is still refused. */
  unsigned char full[8];memcpy(full,bytes,sizeof bytes<sizeof full?sizeof bytes:sizeof full);full[3]=full[4]=0xff;
  r=p.reads[0];r.is_signed=0;r.signal=N57_PEDAL;r.scale=0.001526;r.add=0;
  assert(n57_decode(&r,full,sizeof bytes,&value)==0 && value==100.0);
  r.scale=0.00156;assert(n57_decode(&r,full,sizeof bytes,&value)<0);
 }
 put("N57PROFILE 1\nname fixture\ntarget 12\ntester f4\nverified 1\n");
 assert(n57_profile_load("out/host/test.profile",&p,err,sizeof err)<0);
 put("N57PROFILE 1\nname fixture\ntarget 12\ntester f4\nverified 0\nread 0 2e1234 6e1234 3 2 0 0 1 0\n");
 assert(n57_profile_load("out/host/test.profile",&p,err,sizeof err)<0);
 put("N57PROFILE 1\nname fixture\ntarget 12\ntarget 13\ntester f4\nverified 0\n");
 assert(n57_profile_load("out/host/test.profile",&p,err,sizeof err)<0);
 n57_init(&m,1);m.units_cv=0;m.favorites[0]=N57_RAIL;
 assert(n57_settings_save("out/host/settings.ini",&m)==0);
 n57_init(&n,1);assert(n57_settings_load("out/host/settings.ini",&n)==0);
 assert(n.units_cv==0 && n.favorites[0]==N57_RAIL && n.demo==1);
 assert(n57_log_open(&log,"out/host/logs",512,2048)==0);
 for(i=0;i<20;i++){n57_demo(&m,i*1000u);assert(n57_log_write(&log,&m,i*1000u)==0);}
 assert(n57_log_error(&log,20000u,"NRC 31","2C01F30342010102")==0);
 {char row[80];FILE *f;sprintf(row,"out/host/logs/session-%08u.csv",log.index);n57_log_close(&log);assert(!log.failed);
  assert(n57_log_error(&log,0,"NRC 31","22F303")<0);f=fopen(row,"rb");assert(f);
  while(fgets(row,sizeof row,f)){}
  fclose(f);assert(!strcmp(row,"20000,error,NRC 31,2C01F30342010102,0,0\n"));}
 assert(n57_log_export("out/host/logs","out/host/export")==0);
 assert(n57_log_open(&log,"out/host/no-parent/missing",512,2048)<0);
 puts("profile/storage: bounds, signed scales, read-only gate, settings, rotation, export OK");return 0;
}
