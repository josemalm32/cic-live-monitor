#include "n57/core.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static N57Model m;
int main(void) {
 char wire[N57_WIRE_MAX]; N57Model other; unsigned i;
 n57_init(&m,0); assert(!n57_valid(&m,N57_RPM,0));
 assert(n57_sample(&m,N57_RPM,3000,1000,N57_DIAG)==0);
 assert(n57_valid(&m,N57_RPM,6999)); assert(!n57_valid(&m,N57_RPM,7000));
 assert(n57_sample(&m,N57_RPM,-1,1001,N57_DIAG)<0);
 assert(!n57_valid(&m,N57_RPM,1001));
 assert(n57_sample(&m,N57_RPM,3000,1000,N57_DEMO)<0);
 n57_sample(&m,N57_RPM,3000,2000,N57_DIAG);
 n57_sample(&m,N57_TORQUE,500,3000,N57_DIAG);
 n57_derive(&m,3000); assert(n57_valid(&m,N57_POWER,3000));
 assert(fabs(m.sample[N57_POWER].value-157.0796327)<0.001);
 n57_sample(&m,N57_TORQUE,500,3001,N57_DIAG);
 n57_derive(&m,3001); assert(!n57_valid(&m,N57_POWER,3001));
 n57_sample(&m,N57_MAP,2400,3000,N57_DIAG);
 n57_derive(&m,3000); assert(!n57_valid(&m,N57_BOOST,3000));
 n57_sample(&m,N57_BARO,950,3000,N57_DIAG);
 n57_derive(&m,3000); assert(fabs(m.sample[N57_BOOST].value-1.45)<0.0001);
 n57_derive(&m,9000); assert(!n57_valid(&m,N57_BOOST,9000));
 n57_init(&m,0); n57_sample(&m,N57_RPM,1000,0xfffffff0u,N57_DIAG);
 assert(n57_valid(&m,N57_RPM,50));
 assert(n57_wire_is_value("N57/1 S 0 1 1 1") && n57_wire_is_value("N57/1 X 0") && n57_wire_is_value("N57/1 P 1 1 1 1"));
 assert(!n57_wire_is_value("N57/1 PAGE 0 1") && !n57_wire_is_value("N57/1 ") && !n57_wire_is_value("N57/1 T S"));
 n57_init(&other,0);
 assert(n57_wire_read(&other,"N57/1 P 3000 500 1000 1",strlen("N57/1 P 3000 500 1000 1"))==0);
 assert(other.sample[N57_RPM].stamp==1000 && other.sample[N57_TORQUE].stamp==1000);
 n57_derive(&other,1000);assert(fabs(other.sample[N57_POWER].value-157.0796327)<0.001);
 assert(n57_wire_read(&other,"N57/1 P 4000 1001 1100 1",strlen("N57/1 P 4000 1001 1100 1"))<0);
 assert(other.sample[N57_RPM].value==3000 && other.sample[N57_TORQUE].value==500);
 n57_init(&other,0);
 assert(n57_wire_sample(wire,sizeof wire,N57_RPM,&m.sample[N57_RPM])>0);
 assert(n57_wire_read(&other,wire,strlen(wire))==0);
 assert(other.sample[N57_RPM].value==1000);
 assert(n57_wire_read(&other,"N57/1 X 0",9)==0);
 assert(other.sample[N57_RPM].quality==N57_MISSING);
 assert(n57_wire_read(&other,"N57/2 S 0 1 1 1",17)<0);
 assert(n57_wire_read(&other,"N57/1 S 0 nan 1 1",18)<0);
 assert(n57_wire_read(&other,"N57/1 S 0 1000 1 1 junk",23)<0);
 assert(n57_wire_read(&other,"N57/1 S 99 1000 1 1",21)<0);
 assert(n57_wire_read(&other,"N57/1 S 0 1000 1 1\0junk",23)<0);
 n57_init(&m,1); n57_demo(&m,0); assert(n57_valid(&m,N57_RPM,0));
 assert(m.sample[N57_RPM].source==N57_DEMO);
 assert(n57_sample(&m,N57_RPM,1000,0,N57_DIAG)<0);
 assert(n57_key(&m,13,2,1)==N57_CMD_NONE && m.page==N57_DPF);
 n57_key(&m,14,1,1); assert(m.page==N57_ENGINE);
 n57_key(&m,8,1,1); assert(m.detail);
 assert(n57_key(&m,2,1,1)==N57_CMD_NONE && !m.detail);
 assert(n57_key(&m,2,1,1)==N57_CMD_EXIT);
 n57_key(&m,13,1,0); assert(m.page==N57_ENGINE);
 n57_init(&m,1);
 for(i=0;i<400;i++){n57_demo(&m,i*1000u);n57_tick(&m,i*1000u);}
 assert(m.history_count==N57_HISTORY);
 assert(n57_interval(N57_RPM,N57_DRIVE)==100);
 assert(n57_interval(N57_COOLANT,N57_DRIVE)==1000);
 assert(n57_interval(N57_SOOT,N57_DPF)==5000);
 assert(n57_interval(N57_RAIL,N57_DRIVE)>n57_interval(N57_RAIL,N57_ENGINE));
 n57_init(&m,0);m.page=N57_DRIVE;
 assert(n57_needed(&m)==((1u<<N57_RPM)|(1u<<N57_TORQUE)|(1u<<N57_OIL)|(1u<<N57_COOLANT)|(1u<<N57_MAP)|(1u<<N57_BARO)));
 m.page=N57_DIAG_PAGE;assert(n57_needed(&m)==0);m.page=N57_SETTINGS;assert(n57_needed(&m)==0);
 m.limits[1]=110;assert(n57_needed(&m)==(1u<<N57_OIL));m.limits[1]=0;
 m.page=N57_CHARTS;m.favorites[2]=N57_RAIL;assert((n57_needed(&m)&(1u<<N57_RAIL)) && !(n57_needed(&m)&(1u<<N57_SOOT)));
 m.page=N57_DPF;assert((n57_needed(&m)&(1u<<N57_SOOT)) && !(n57_needed(&m)&(1u<<N57_RPM)));
 n57_init(&m,0);n57_sample(&m,N57_COOLANT,105,0,N57_DIAG);
 assert(n57_alert(&m,0)==0);m.limits[0]=100;assert(n57_alert(&m,0)==1);
 assert(n57_alert(&m,15000)==0);
 m.page=N57_SETTINGS;m.selected=4;n57_key(&m,12,1,1);assert(m.limits[0]==105);
 n57_init(&m,0);m.detail=1;m.page=N57_CHARTS;m.selected=N57_RAIL;
 n57_key(&m,12,1,1);assert(m.favorites[0]==N57_RAIL && m.favorite_slot==1);
 puts("core: validity, wrap, derived values, IPC, demo, navigation, history, scheduler OK");
 return 0;
}
