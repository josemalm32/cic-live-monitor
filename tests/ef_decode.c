/* Replay offline oracle samples through the production loader and decoder. */
#include "n57/diag.h"
#include "profile_file.h"
#include <stdio.h>
#include <math.h>
#include <string.h>
int main(int argc,char **argv)
{
 static N57Profile p;
 char error[128];
 unsigned id,raw,i,k,passed=0,total=0;unsigned long long seen=0;
 double expected;
 if(argc!=2 || n57_profile_load(argv[1],&p,error,sizeof error) || !p.count || p.verified || p.match_size)return 2;
 while(scanf("%u %u %lf",&id,&raw,&expected)==3){
  unsigned char data[N57_DIAG_BYTES]={0};
  double actual=0;
  int rc;
  N57Read *r;
  for(i=0;i<p.count && p.reads[i].signal!=id;i++){}
  if(i==p.count)return 3;
  r=p.reads+i;
  memcpy(data,r->prefix,r->prefix_size);
  for(k=0;k<r->width;k++)data[r->offset+(r->little?k:r->width-1-k)]=(unsigned char)(raw>>(8*k));
  rc=n57_decode(r,data,r->offset+r->width,&actual);
  if(rc){
   if(expected>n57_definition[id].min+1e-5 && expected<n57_definition[id].max-1e-5)return 4;
  }else{
   if(fabs(actual-expected)>1e-4+1e-5*fabs(expected))return 5;
   passed++;
   seen|=1ull<<id;
  }
  total++;
 }
 printf("%u %u %llu\n",total,passed,seen);
 return 0;
}
