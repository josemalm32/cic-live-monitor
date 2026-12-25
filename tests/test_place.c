#include "n57/place.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static unsigned char b[64];
static unsigned wide(const char *s,int length,int little)
{
 unsigned n=0,i,k=(unsigned)strlen(s);
 b[n++]=0;b[n++]=9;
 if(length){b[n++]=0;b[n++]=(unsigned char)k;}
 for(i=0;i<k;i++){b[n+(little?0:1)]=(unsigned char)s[i];b[n+(little?1:0)]=0;n+=2;}
 b[n++]=0;b[n++]=0;return n;
}
int main(void)
{
 int32_t lat=0,lon=0;double v=0;static N57Model m;unsigned i;
 for(i=0;i<4;i++){
  assert(!n57_place_position(b,wide("119304647,-59652324",(int)i&1,(int)i>>1),&lat,&lon));
  assert(lat==119304647 && lon==-59652324);
 }
 /* West as a number above 2^31 is the same place. */
 assert(!n57_place_position(b,wide("119304647,4235314972",1,0),&lat,&lon) && lon==-59652324);
 assert(n57_place_position(b,wide("0,0",1,0),&lat,&lon)<0);
 assert(n57_place_position(b,wide("119304647",1,0),&lat,&lon)<0);
 assert(n57_place_position(b,wide("119304647,",1,0),&lat,&lon)<0);
 assert(n57_place_position(b,wide("2000000000,5",1,0),&lat,&lon)<0);
 assert(n57_place_position(b,wide("99999999999,5",1,0),&lat,&lon)<0);
 assert(n57_place_position(b,0,&lat,&lon)<0 && n57_place_position(b,1,&lat,&lon)<0);
 assert(!n57_place_speed(b,wide("87",1,0),&v) && v==87);
 assert(!n57_place_speed(b,wide("87.5",0,0),&v) && v==87.5);
 {static const unsigned char n[]={0,4,0,0,0,120},far[]={0,4,0,9,0,120};assert(!n57_place_speed(n,6,&v) && v==120 && n57_place_speed(far,6,&v)<0);}
 assert(n57_place_speed(b,wide("-5",1,0),&v)<0 && n57_place_speed(b,wide("1,2",1,0),&v)<0);
 assert(n57_place_read(&m,"N57/1 POS 119304647 -59652324",700) && fabs(m.place.lat-10.0)<1e-6 && fabs(m.place.lon+5.0)<1e-6);
 assert(n57_place_read(&m,"N57/1 SPEED 87.5",800) && m.place.speed==87.5 && m.place.speed_stamp==800);
 assert(!n57_place_read(&m,"N57/1 POS 1",0) && !n57_place_read(&m,"N57/1 POS 1 2 3",0) && !n57_place_read(&m,"N57/1 PAGE 0 0 0",0));
 puts("place: position, speed and packets OK");return 0;
}
