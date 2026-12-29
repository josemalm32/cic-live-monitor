#include "n57/place.h"
#include <stdio.h>
#include <string.h>
/* The text of a string Parcel: UTF-16 after a type and perhaps a length, which are never one of these characters. */
static int text_of(const unsigned char *b,unsigned size,char out[40])
{
 unsigned high,i,n=0;
 for(high=0;high<2 && !n;high++)for(i=0;i+1<size;i+=2){
  unsigned char c=b[i+1-high];
  if(b[i+high] || !((c>='0' && c<='9') || c==',' || c=='.' || c=='-')){if(n)break;continue;}
  if(n==39)return -1;
  out[n++]=(char)c;
 }
 out[n]=0;return n?0:-1;
}
static int whole(const char **s,uint32_t *out)
{
 const char *p=*s;int minus=*p=='-';unsigned long long v=0;unsigned digits=0;
 if(minus)p++;
 for(;*p>='0' && *p<='9';p++){v=v*10u+(unsigned)(*p-'0');if(++digits>10)return -1;}
 if(!digits || v>(minus?0x80000000ull:0xffffffffull))return -1;
 *out=minus?0u-(uint32_t)v:(uint32_t)v;*s=p;return 0;
}
int n57_place_position(const unsigned char *b,unsigned size,int32_t *lat,int32_t *lon)
{
 char text[40];const char *s=text;uint32_t a,o;
 if(text_of(b,size,text) || whole(&s,&a) || *s++!=',' || whole(&s,&o) || *s)return -1;
 *lat=(int32_t)a;*lon=(int32_t)o;
 if((!a && !o) || *lat>0x40000000 || *lat<-0x40000000)return -1; /* 0,0 = no position since the start; 90 degrees */
 return 0;
}
/* The number of the value, 231, and the value in tenths of km/h, 4 bytes each. */
int n57_place_speed(const unsigned char *b,unsigned size,double *kmh)
{
 unsigned v;
 if(size!=8 || b[0] || b[1] || b[2] || b[3]!=231 || b[4] || b[5])return -1;
 v=(unsigned)b[6]<<8|b[7];
 if(v>4000)return -1;
 *kmh=v/10.0;return 0;
}
/* "date,time,fuel,pressure,temperature,consumption,distance" as BMW writes it: pressure 1 bar 2 kPa 3 psi,
 * temperature 1 C 2 F, distance 1 km 2 miles. */
int n57_place_units(const unsigned char *b,unsigned size,unsigned *car)
{
 char text[40];unsigned date,time,fuel,pressure,temperature,consumption,distance;int used=0;
 if(text_of(b,size,text) || sscanf(text,"%u,%u,%u,%u,%u,%u,%u%n",&date,&time,&fuel,&pressure,&temperature,&consumption,&distance,&used)!=7 ||
    text[used] || (!pressure && !temperature && !distance))return -1; /* all 0 = not known yet */
 *car=(pressure==2?N57_CAR_KPA:pressure==3?N57_CAR_PSI:0u)|(temperature==2?N57_CAR_F:0u)|(distance==2?N57_CAR_MILES:0u);
 return 0;
}
int n57_place_read(N57Model *m,const char *packet,uint32_t now)
{
 long lat,lon;double v;int used=0;
 if(sscanf(packet,"N57/1 POS %ld %ld %n",&lat,&lon,&used)==2 && used && !packet[used]){
  m->place.lat=(double)lat*360.0/4294967296.0;m->place.lon=(double)lon*360.0/4294967296.0;
  m->place.stamp=now;m->place.known=1;return 1;
 }
 used=0;
 if(sscanf(packet,"N57/1 SPEED %lf %n",&v,&used)==1 && used && !packet[used]){
  m->place.speed=v;m->place.speed_stamp=now;m->place.speed_known=1;return 1;
 }
 return 0;
}
