#include "n57/screens.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const N57Definition n57_definition[N57_SIGNALS] = {
 {"RPM","rpm",0,10000,2000}, {"Refrigerante","C",-50,150,5000},
 {"Aceite","C",-50,180,5000}, {"Admision absoluta","hPa",100,4500,2000},
 {"Atmosferica","hPa",400,1200,5000}, {"Par motor","Nm",-300,1000,2000},
 {"Turbo objetivo abs.","hPa",100,4500,2000}, {"Rail","bar",0,2500,2000},
 {"Rail objetivo","bar",0,2500,2000}, {"Admision","C",-50,150,5000},
 {"Caudal aire","g/s",0,600,2000}, {"Inyeccion","mg/ciclo",0,200,2000},
 {"Escape","C",-50,1100,5000}, {"Entrada DPF","C",-50,1100,5000},
 {"Diferencial DPF","hPa",-20,1000,15000}, {"Hollin","g",0,200,15000},
 {"Ceniza","g",0,500,15000}, {"Regenerando","",0,1,15000},
 {"Desde regeneracion","km",0,50000,15000}, {"Acelerador","%",0,100,2000},
 {"Correccion 1","mg/ciclo",-20,20,2000}, {"Correccion 2","mg/ciclo",-20,20,2000},
 {"Correccion 3","mg/ciclo",-20,20,2000}, {"Correccion 4","mg/ciclo",-20,20,2000},
 {"Correccion 5","mg/ciclo",-20,20,2000}, {"Correccion 6","mg/ciclo",-20,20,2000},
 {"Avance encendido","deg",-40,70,2000}, {"Lambda banco 1","",0,16,2000},
 {"Lambda banco 2","",0,16,2000}, {"Mariposa","%",-5,110,2000},
 {"Wastegate","%",0,100,2000}, {"Baja presion gasolina","bar",0,12,2000},
 {"Turbo relativo","bar",-1,4,2000}, {"Potencia estimada","kW",-200,600,2000},
 {"Diferencial DPF filtrado","hPa",-20,1000,15000}, {"Diferencial DPF sin corregir","hPa",-20,1000,15000}
};

void n57_init(N57Model *m, int demo)
{
#ifdef N57_PRODUCTION
 demo=0;
#endif
 memset(m,0,sizeof *m);
 m->available=(N57_BIT(N57_SIGNALS)-1u)&~N57_PETROL_MASK&~N57_EXPORT_MASK; /* the demo is an N57 diesel */
 m->demo=demo!=0; m->units_cv=1;
 m->favorites[0]=N57_RPM; m->favorites[1]=N57_BOOST; m->favorites[2]=N57_OIL;
 strcpy(m->status,demo?"DEMO - sin conexion al vehiculo":"ECU sin identificar");
 strcpy(m->identity,demo?"N57 3.0 / datos simulados":"Sin identificacion verificada");
}

int n57_sample(N57Model *m,unsigned id,double value,uint32_t stamp,unsigned source)
{
 N57Sample *s;
 if(id>=N57_SIGNALS || source<N57_DIAG || source>N57_DEMO ||
    (m->demo && source!=N57_DEMO) || (!m->demo && source==N57_DEMO)) return -1;
 s=&m->sample[id];
 if(value!=value || value<n57_definition[id].min || value>n57_definition[id].max) {
  s->quality=N57_REJECTED; return -1;
 }
 s->value=value; s->stamp=stamp; s->source=source; s->quality=N57_VALID;
 if(!m->peak_valid[id] || value>m->peaks[id]) {m->peaks[id]=value;m->peak_valid[id]=1;}
 return 0;
}

int n57_valid(const N57Model *m,unsigned id,uint32_t now)
{
 return id<N57_SIGNALS && m->sample[id].quality==N57_VALID &&
        (uint32_t)(now-m->sample[id].stamp)<3u*n57_definition[id].ttl;
}

/* Power needs RPM and torque of about the same moment. Read one by one they are up to one round
 * of reads apart: about 1 s with every signal being logged. Read together they share the stamp. */
#define PAIR_MS 1000u
static int synchronized(const N57Sample *a,const N57Sample *b)
{
 return a->source==b->source &&
  ((uint32_t)(a->stamp-b->stamp)<=PAIR_MS || (uint32_t)(b->stamp-a->stamp)<=PAIR_MS);
}

void n57_derive(N57Model *m,uint32_t now)
{
 N57Sample *rpm=&m->sample[N57_RPM], *torque=&m->sample[N57_TORQUE];
 m->sample[N57_POWER].quality=N57_MISSING;
 m->sample[N57_BOOST].quality=N57_MISSING;
 if(n57_valid(m,N57_RPM,now) && n57_valid(m,N57_TORQUE,now) && synchronized(rpm,torque))
  n57_sample(m,N57_POWER,torque->value*rpm->value*0.00010471975511966,
             (uint32_t)(now-rpm->stamp)>(uint32_t)(now-torque->stamp)?rpm->stamp:torque->stamp,rpm->source);
 if(n57_valid(m,N57_MAP,now) && n57_valid(m,N57_BARO,now) &&
    m->sample[N57_MAP].source==m->sample[N57_BARO].source)
  n57_sample(m,N57_BOOST,(m->sample[N57_MAP].value-m->sample[N57_BARO].value)/1000.0,
             m->sample[N57_MAP].stamp,m->sample[N57_MAP].source);
}

void n57_tick(N57Model *m,uint32_t now)
{
 N57Point *p; unsigned i;
 n57_derive(m,now);
 if(m->history_count && (uint32_t)(now-m->history_stamp)<1000u) return;
 p=&m->history[m->history_head]; memset(p,0,sizeof *p);p->stamp=now;
 for(i=0;i<3;i++) if(n57_valid(m,m->favorites[i],now)) {
  p->valid|=1u<<i;p->value[i]=m->sample[m->favorites[i]].value;
 }
 m->history_head=(m->history_head+1u)%N57_HISTORY;
 if(m->history_count<N57_HISTORY) ++m->history_count;
 m->history_stamp=now;
}

#ifndef N57_PRODUCTION
void n57_demo(N57Model *m,uint32_t now)
{
 unsigned i; double load=0.5+0.5*sin((double)(now%30000u)/4774.65);
 if(!m->demo) return;
 for(i=0;i<N57_SIGNALS;i++) {
  double v=0;
  switch(i) {
  case N57_RPM:v=800+3400*load;break;
  case N57_COOLANT:v=89+3*load;break;
  case N57_OIL:v=97+8*load;break;
  case N57_MAP:v=1000+1600*load;break;
  case N57_BARO:v=1005;break;
  case N57_TORQUE:v=65+430*load;break;
  case N57_BOOST_TARGET:v=1050+1600*load;break;
  case N57_RAIL:v=320+1200*load;break;
  case N57_RAIL_TARGET:v=340+1200*load;break;
  case N57_IAT:v=30+9*load;break;
  case N57_MAF:v=15+140*load;break;
  case N57_INJECTION:v=8+62*load;break;
  case N57_EGT:v=180+420*load;break;
  case N57_EGT_DPF:v=170+380*load;break;
  case N57_DPF_DIFF:v=8+65*load;break;
  case N57_SOOT:v=18.4;break;
  case N57_ASH:v=32.8;break;
  case N57_REGEN_DISTANCE:v=246;break;
  case N57_PEDAL:v=100*load;break;
  case N57_IGNITION:v=8+22*(1-load);break;
  case N57_LAMBDA1:case N57_LAMBDA2:v=1.0-0.18*load;break;
  case N57_THROTTLE:v=4+80*load;break;
  case N57_WASTEGATE:v=12+70*load;break;
  case N57_FUEL_LOW:v=5.0;break;
  default:if(i>=N57_CORR1 && i<=N57_CORR6)v=((int)i-22)*0.12;break;
  }
  if(i<N57_BOOST) n57_sample(m,i,v,now,N57_DEMO);
 }
 n57_derive(m,now);
}

#endif
/* Pages with values: everything but Diagnosis and Settings. */
#define LIVE(page) ((page)!=N57_DIAG_PAGE && (page)!=N57_SETTINGS)
static const N57UserPage *user_page(const N57Model *m,unsigned page)
{
 return m->screens && page>=N57_PAGES && page-N57_PAGES<m->screens->pages?&m->screens->page[page-N57_PAGES]:NULL;
}
unsigned n57_page_order(const N57Model *m,unsigned out[N57_TABS])
{
 unsigned i,n=0;
 if(m->screens && m->screens->pages)
  for(i=0;i<m->screens->pages;i++)out[n++]=m->screens->page[i].stock?m->screens->page[i].page:N57_PAGES+i;
 else for(i=0;i<N57_DIAG_PAGE;i++)out[n++]=i;
 out[n++]=N57_DIAG_PAGE;out[n++]=N57_SETTINGS;return n;
}
unsigned n57_first_page(const N57Model *m)
{
 unsigned order[N57_TABS],i=0;
 if(!m->screens || !m->screens->pages)return !m->available || n57_visible(m,N57_DRIVE)?N57_DRIVE:n57_visible(m,N57_ENGINE)?N57_ENGINE:N57_DIAG_PAGE;
 n57_page_order(m,order);
 if(m->available)while(!n57_visible(m,order[i]))i++;
 return order[i];
}
#define HAS(id) (mask & N57_BIT(id))
unsigned n57_setting_visible(const N57Model *m,unsigned index)
{
 static const unsigned alert[]={N57_COOLANT,N57_OIL,N57_BOOST};
 if(index>=7 && index<=9)return 1;
 if(index==10)return m->screens && (m->screens->pages || m->screens->lists);
 if(index==0)return !!(m->available & N57_BIT(N57_POWER));
 return index<4 || (index<7 && (m->available & N57_BIT(alert[index-4])));
}
unsigned n57_visible(const N57Model *m,unsigned page)
{
 N57Mask mask=m->available;
 if(page>=N57_USER_LIST)return 1;
 if(page>=N57_PAGES)return mask && user_page(m,page);
 if(page==N57_DPF)return !!(mask & (N57_FILTER_MASK|N57_PETROL_MASK));
 if(page==N57_ENGINE)return !!(mask & N57_ENGINE_MASK);
 if(page==N57_DRIVE)return !!(mask & N57_DRIVE_MASK);
 return page==N57_CHARTS?!!mask:1u;
}
void n57_available(N57Model *m,N57Mask mask)
{
 unsigned i,j;
 mask&=N57_READ_MASK;
 if(HAS(N57_MAP) && HAS(N57_BARO))mask|=N57_BIT(N57_BOOST);
 if(HAS(N57_RPM) && HAS(N57_TORQUE))mask|=N57_BIT(N57_POWER);
 if(m->available==mask)return;
 m->available=mask;m->history_count=m->history_head=m->detail=0;
 if(!n57_visible(m,m->page))m->page=N57_DIAG_PAGE;
 m->selected=m->page==N57_SETTINGS && !n57_setting_visible(m,0);
 if(!mask)return;
 if(LIVE(m->page))while(!HAS(m->selected))m->selected++;
 for(i=0;i<3;i++)if(!HAS(m->favorites[i])){
  for(j=0;j<N57_SIGNALS;j++)if(HAS(j) && (!i || j!=m->favorites[0]) && (i<2 || j!=m->favorites[1]))break;
  if(j==N57_SIGNALS)for(j=0;!HAS(j);j++){}
  m->favorites[i]=j;
 }
}
#undef HAS

int n57_key(N57Model *m,unsigned key,unsigned steps,unsigned pressed)
{
 unsigned count;
 if(!pressed) return N57_CMD_NONE;
 if(steps>24) steps=24;
 if(!steps) steps=1;
 if(m->page==N57_DIAG_PAGE){
  unsigned *at=m->opened_fault?&m->scroll:&m->fault_index;
  count=m->opened_fault?m->freeze_count:m->dtc_count+1;
  if(key==2 && m->opened_fault){m->opened_fault=0;return N57_CMD_NONE;}
  if(key==13 || key==14 || key==9 || key==10){
   if(key==13 || key==10){if(count)*at=*at+steps<count?*at+steps:count-1;}
   else *at=*at>steps?*at-steps:0;
   return N57_CMD_NONE;
  }
  if(key==8 && m->opened_fault){m->opened_fault=0;return N57_CMD_NONE;}
  if(key==11 || key==12)m->opened_fault=0;
 }
 if(key==2) {if(m->detail){m->detail=0;return N57_CMD_NONE;}return N57_CMD_EXIT;}
 if(key==8) {
  if(m->page==N57_DIAG_PAGE) return m->live_only?N57_CMD_NONE:N57_CMD_DTC;
  if(m->page==N57_SETTINGS) {
   if(m->selected==7)m->secondary=!m->secondary;
   else if(m->selected==8)m->layout=(m->layout+1u)%N57_LAYOUTS;
   else if(m->selected==0)m->units_cv=!m->units_cv;
   else if(m->selected==1)return N57_CMD_LOG;
   else if(m->selected==2)return N57_CMD_EXPORT;
   else if(m->selected==9)return N57_CMD_IMPORT;
   else if(m->selected==10)return N57_CMD_STOCK;
   else if(m->selected==3){memset(m->peak_valid,0,sizeof m->peak_valid);}
   return N57_CMD_NONE;
  }
  m->detail=!m->detail;return N57_CMD_NONE;
 }
 if(m->page==N57_SETTINGS && m->selected>=4 && m->selected<=6 && (key==11 || key==12)){
  unsigned at=m->selected-4;double step=at==2?0.1:5.0;
  double max=at==2?4.0:180.0,min=at==2?0.5:60.0;
  double next=m->limits[at]+(key==12?step:-step);
  if(m->limits[at]==0 && key==12)next=min;
  if(next<min)next=0;
  if(next>max)next=max;
  m->limits[at]=next;
 }else if(m->page==N57_DRIVE && !m->detail && (key==9 || key==10)) {
  /* Driving page: up/down switch the presentation */
  m->layout=(m->layout+(key==10?1u:N57_LAYOUTS-1u))%N57_LAYOUTS;
 }else if(key==9 || key==10) {
  count=m->page==N57_SETTINGS?N57_SETTINGS_ITEMS:(unsigned)N57_SIGNALS;
  do {m->selected=(m->selected+(key==10?1u:count-1u))%count;}
  while(m->page==N57_SETTINGS?!n57_setting_visible(m,m->selected):(m->available && !(m->available>>m->selected&1u)));
 } else if(m->detail && (key==11 || key==12)) {
  if(key==12){m->favorites[m->favorite_slot]=m->selected;m->favorite_slot=(m->favorite_slot+1u)%3u;}
  else m->favorite_slot=(m->favorite_slot+2u)%3u;
  m->history_count=0; m->history_head=0;
 } else if(key==13 || key==14 || key==11 || key==12) {
  unsigned order[N57_TABS],at=0;
  count=n57_page_order(m,order);
  while(at<count-1u && order[at]!=m->page)at++;
  while(steps--){
   do {at=(at+((key==13 || key==12)?1u:count-1u))%count;m->page=order[at];}
   while(!n57_visible(m,m->page));
  }
  m->selected=m->page==N57_SETTINGS && !n57_setting_visible(m,0);m->detail=0;
  if(LIVE(m->page) && m->available)while(!(m->available>>m->selected&1u))m->selected++;
 }
 return N57_CMD_NONE;
}

unsigned n57_drive_signals(const N57Model *m,unsigned ids[N57_DRIVE_SLOTS])
{
 /* The usual six, then the replacements for those the engine does not have. */
 static const unsigned order[]={N57_RPM,N57_BOOST,N57_POWER,N57_TORQUE,N57_OIL,N57_COOLANT,
  N57_MAP,N57_MAF,N57_IAT,N57_THROTTLE,N57_IGNITION,N57_PEDAL,N57_RAIL,N57_EGT};
 unsigned i,count=0;
 for(i=0;i<sizeof order/sizeof *order && count<N57_DRIVE_SLOTS;i++){
  if(!(m->available & N57_BIT(order[i])))continue;
  if(order[i]==N57_MAP && (m->available & N57_BIT(N57_BOOST)))continue; /* same reading twice */
  ids[count++]=order[i];
 }
 return count;
}

unsigned n57_page_signals(const N57Model *m,unsigned page,unsigned ids[N57_PAGE_SLOTS])
{
 static const unsigned engine[]={N57_MAP,N57_BOOST_TARGET,N57_RAIL,N57_RAIL_TARGET,N57_IAT,N57_MAF,N57_INJECTION,N57_PEDAL,
  N57_CORR1,N57_CORR2,N57_CORR3,N57_CORR4,N57_CORR5,N57_CORR6};
 static const unsigned dpf[]={N57_REGEN,N57_SOOT,N57_ASH,N57_DPF_DIFF,N57_EGT,N57_EGT_DPF,N57_REGEN_DISTANCE,
  N57_IGNITION,N57_LAMBDA1,N57_LAMBDA2,N57_THROTTLE,N57_WASTEGATE,N57_FUEL_LOW};
 const unsigned *list;unsigned i,count;const N57UserPage *p=user_page(m,page);
 if(page>=N57_USER_LIST){
  const N57UserList *l;
  if(!m->screens || page-N57_USER_LIST>=m->screens->lists)return 0;
  l=&m->screens->list[page-N57_USER_LIST];
  for(i=0;i<l->count;i++)ids[i]=l->signal[i];
  return l->count;
 }
 if(p){
  N57Mask seen=0;unsigned k;
  for(count=i=0;i<p->count;i++)for(k=0;k<p->widget[i].count;k++){
   unsigned id=p->widget[i].signal[k];
   if(!(seen & N57_BIT(id)) && count<N57_PAGE_SLOTS){seen|=N57_BIT(id);ids[count++]=id;}
  }
  return count;
 }
 switch(page){
 case N57_DRIVE:return n57_drive_signals(m,ids);
 case N57_ENGINE:list=engine;count=sizeof engine/sizeof *engine;break;
 case N57_DPF:list=dpf;count=sizeof dpf/sizeof *dpf;break;
 case N57_CHARTS:list=m->favorites;count=3;break;
 default:return 0; /* Diagnosis and Settings show no live values */
 }
 for(i=0;i<count;i++)ids[i]=list[i];
 return count;
}

N57Mask n57_needed(const N57Model *m)
{
 static const unsigned alert[]={N57_COOLANT,N57_OIL,N57_BOOST};
 unsigned ids[N57_PAGE_SLOTS],count=n57_page_signals(m,m->page,ids),i;
 N57Mask mask=0;
#define NEED(id) mask|=N57_BIT(id)
 for(i=0;i<count;i++)if(ids[i]<N57_SIGNALS)NEED(ids[i]);
 for(i=0;i<3;i++)if(m->limits[i]>0)NEED(alert[i]);
 if(mask&N57_BIT(N57_BOOST)){NEED(N57_MAP);NEED(N57_BARO);}
 if(mask&N57_BIT(N57_POWER)){NEED(N57_RPM);NEED(N57_TORQUE);}
#undef NEED
 return mask&m->available&N57_READ_MASK; /* derived signals are never read from the ECU */
}

unsigned n57_interval(unsigned id,unsigned page)
{
 unsigned base;
 if(id>=N57_BOOST) return 0;
 base=n57_definition[id].ttl==15000?5000u:(n57_definition[id].ttl==5000?1000u:100u);
 if(page!=N57_ENGINE && (id==N57_RAIL || id==N57_RAIL_TARGET ||
    id==N57_INJECTION || id==N57_MAF || (id>=N57_CORR1 && id<=N57_CORR6))) base=1000;
 return base;
}

int n57_wire_sample(char *out,size_t cap,unsigned id,const N57Sample *s)
{
 if(cap<N57_WIRE_MAX || id>=N57_BOOST) return -1;
 if(s->quality!=N57_VALID)return sprintf(out,"N57/1 X %u",id);
 return sprintf(out,"N57/1 S %u %.9g %lu %u",id,s->value,(unsigned long)s->stamp,s->source);
}

int n57_wire_is_value(const char *wire)
{
 return !strncmp(wire,"N57/1 ",6) && wire[6] && strchr("SPX",wire[6]) && wire[7]==' ';
}

int n57_wire_read(N57Model *m,const char *wire,size_t bytes)
{
 char b[N57_WIRE_MAX];unsigned id,source;unsigned long stamp;double value;int n=0;
 if(!bytes || bytes>=sizeof b || memchr(wire,0,bytes)) return -1;
 memcpy(b,wire,bytes);b[bytes]=0;
 if(!strncmp(b,"N57/1 P ",8)){
  double rpm,torque;
  if(sscanf(b,"N57/1 P %lf %lf %lu %u %n",&rpm,&torque,&stamp,&source,&n)!=4 ||
     !n || b[n] || stamp>0xffffffffUL || source<N57_DIAG || source>N57_DEMO ||
     (m->demo && source!=N57_DEMO) || (!m->demo && source==N57_DEMO) ||
     rpm!=rpm || rpm<n57_definition[N57_RPM].min || rpm>n57_definition[N57_RPM].max ||
     torque!=torque || torque<n57_definition[N57_TORQUE].min || torque>n57_definition[N57_TORQUE].max)return -1;
  /* Validate both before updating either: a renderer frame never sees half a job. */
  n57_sample(m,N57_RPM,rpm,(uint32_t)stamp,source);
  n57_sample(m,N57_TORQUE,torque,(uint32_t)stamp,source);
  return 0;
 }
 if(sscanf(b,"N57/1 X %u %n",&id,&n)==1 && n && !b[n] && id<N57_BOOST){
  m->sample[id].quality=N57_MISSING;return 0;
 }
 n=0;
 if(sscanf(b,"N57/1 S %u %lf %lu %u %n",&id,&value,&stamp,&source,&n)!=4 ||
    !n || b[n] || stamp>0xffffffffUL || id>=N57_BOOST) return -1;
 return n57_sample(m,id,value,(uint32_t)stamp,source);
}

double n57_display_value(const N57Model *m,unsigned id)
{
 return m->sample[id].value*(id==N57_POWER && m->units_cv?1.3596216173:1.0);
}
const char *n57_display_unit(const N57Model *m,unsigned id)
{
 return id==N57_POWER && m->units_cv?"CV":n57_definition[id].unit;
}
unsigned n57_alert(const N57Model *m,uint32_t now)
{
 static const unsigned ids[]={N57_COOLANT,N57_OIL,N57_BOOST};unsigned i,mask=0;
 for(i=0;i<3;i++)if(m->limits[i]>0 && n57_valid(m,ids[i],now) && m->sample[ids[i]].value>m->limits[i])mask|=1u<<i;
 return mask;
}
