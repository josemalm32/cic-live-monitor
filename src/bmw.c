#include "n57/bmw.h"
#include "n57/screens.h"
#include <stdio.h>
#include <string.h>
#define N57_BMW_LIST_TEXT
#include "text.h"
#define PAGE_ITEMS 20u
#define READY_TEXT "ECU identificada / valores de solo lectura"
static const struct {unsigned signal;double min,max,step,start;const char *name;} alert[3]={
 {N57_COOLANT,90,130,5,110,"Aviso personal refrigerante"},
 {N57_OIL,100,160,5,130,"Aviso personal aceite"},
 {N57_BOOST,0.5,3.5,0.25,2,"Aviso personal turbo"}
};
/* The source texts have no accents (the LVGL fonts did not carry them). BMW's font does. */
static const char *const accents[][2]={
 {"Admision","Admisi\xc3\xb3n"},{"Atmosferica","Atmosf\xc3\xa9rica"},{"Inyeccion","Inyecci\xc3\xb3n"},
 {"Hollin","Holl\xc3\xadn"},{"Correccion","Correcci\xc3\xb3n"},{"regeneracion","regeneraci\xc3\xb3n"},
 {"presion","presi\xc3\xb3n"},{"Presion","Presi\xc3\xb3n"},{"averias","aver\xc3\xad""as"},{"Averias","Aver\xc3\xad""as"},
 {"Conduccion","Conducci\xc3\xb3n"},{"conexion","conexi\xc3\xb3n"},{"Conexion","Conexi\xc3\xb3n"},
 {"identificacion","identificaci\xc3\xb3n"},{"Operacion","Operaci\xc3\xb3n"},{"maximos","m\xc3\xa1ximos"},{"max","m\xc3\xa1x"},
 {"sesion","sesi\xc3\xb3n"},{"codigos","c\xc3\xb3""digos"},{"Grafica","Gr\xc3\xa1""fica"},{"grafica","gr\xc3\xa1""fica"},
 {"rechazo","rechaz\xc3\xb3"},{"peticion","petici\xc3\xb3n"},{"valida","v\xc3\xa1lida"},{"linea","l\xc3\xadnea"},{"numero","n\xc3\xbamero"},{"titulo","t\xc3\xadtulo"}
};
static void cut(char *out,size_t cap,const char *s)
{
 size_t n=strlen(s);
 if(n>=cap){n=cap-1;while(n && ((unsigned char)s[n]&0xc0)==0x80)n--;}
 memcpy(out,s,n);out[n]=0;
}
void n57_bmw_text(const N57Bmw *b,const char *s,char *out,size_t cap)
{
 char text[256];size_t n=0;
 s=display_text(s,(int)b->spanish,text,sizeof text);
 if(!b->spanish){cut(out,cap,s);return;}
 {
  char marked[256];
  while(*s && n+8<sizeof marked){
   size_t k=0,i;
   while(letter(s[k]))k++;
   if(!k){marked[n++]=*s++;continue;}
   for(i=0;i<sizeof accents/sizeof *accents;i++)if(strlen(accents[i][0])==k && !strncmp(s,accents[i][0],k))break;
   if(i<sizeof accents/sizeof *accents && n+strlen(accents[i][1])+8<sizeof marked){strcpy(marked+n,accents[i][1]);n+=strlen(accents[i][1]);}
   else {size_t c=k<sizeof marked-n-8?k:sizeof marked-n-8;memcpy(marked+n,s,c);n+=c;if(c<k)break;}
   s+=k;
  }
  marked[n]=0;cut(out,cap,marked);
 }
}
void n57_bmw_title(const N57Bmw *b,unsigned page,char *out,size_t cap)
{
 if(page<N57_USER_LIST)n57_bmw_text(b,n57_bmw_page_name(b,page),out,cap);
 else cut(out,cap,b->m.screens->list[page-N57_USER_LIST].title); /* the words of the user are not translated */
}
const char *n57_bmw_page_name(const N57Bmw *b,unsigned page)
{
 switch(page){
 case N57_DRIVE:return "Conduccion";
 case N57_ENGINE:return "Motor";
 case N57_DPF:return !b->m.available?"DPF / Gasolina":(b->m.available & N57_FILTER_MASK)?"DPF":"Gasolina";
 case N57_DIAG_PAGE:return "Averias";
 default:return "Ajustes";
 }
}
void n57_bmw_reset(N57Bmw *b)
{
 unsigned page=b->page,spanish=b->spanish,serial=b->m.screens_serial;const N57Screens *screens=b->m.screens;
 char note[sizeof b->m.screens_note];
 strcpy(note,b->m.screens_note);
 memset(b,0,sizeof *b);n57_init(&b->m,0);
 b->m.screens=screens;b->m.screens_serial=serial;strcpy(b->m.screens_note,note);
 b->m.available=0;b->m.live_only=1;b->page=page;b->spanish=spanish;
}
void n57_bmw_open(N57Bmw *b,unsigned page)
{
 b->page=page;b->offset=0;b->m.opened_fault=b->m.fault_index=0;
}
N57Mask n57_bmw_needed(N57Bmw *b)
{
 b->m.page=b->page;
 return n57_needed(&b->m);
}
typedef struct {N57Bmw *b;N57BmwRow *row;unsigned count;int form;} List;
static void put(List *l,unsigned kind,unsigned checked,unsigned action,unsigned arg,const char *text)
{
 N57BmwRow *r;
 if(l->count>=N57_BMW_ROWS)return;
 r=&l->row[l->count++];r->kind=kind;r->checked=checked;r->action=action;r->arg=arg;
 n57_bmw_text(l->b,text,r->text,sizeof r->text);
 if(kind)l->form=1;
}
static void number(const N57Bmw *b,unsigned id,double raw,char *out,size_t cap)
{
 const char *unit=n57_display_unit(&b->m,id);double v=raw;
 if(id==N57_POWER && b->m.units_cv)v*=1.3596216173;
 if(!strcmp(unit,"C"))unit="\xc2\xb0""C";
 else if(!strcmp(unit,"deg"))unit="\xc2\xb0";
 snprintf(out,cap,(id==N57_BOOST || (id>=N57_CORR1 && id<=N57_CORR6) || id==N57_LAMBDA1 || id==N57_LAMBDA2 || id==N57_FUEL_LOW)?"%.2f %s":
          id==N57_IGNITION?"%.1f %s":"%.0f %s",v,unit);
}
static void values(List *l,uint32_t now)
{
 N57Bmw *b=l->b;N57Model *m=&b->m;unsigned ids[N57_PAGE_SLOTS],count,i,k,shown=0;
 count=n57_page_signals(m,b->page,ids);
 for(i=0;i<count;i++){
  char line[160],value[48],most[48];unsigned id=ids[i];const char *warn="";
  if(!(m->available & N57_BIT(id)) && (b->page<N57_USER_LIST || !m->available))continue;
  shown++;
  if(!n57_valid(m,id,now))strcpy(value,"--");
  else if(id==N57_REGEN)strcpy(value,m->sample[id].value>=0.5?"Activa":"Inactiva");
  else number(b,id,m->sample[id].value,value,sizeof value);
  for(k=0;k<3;k++)if(alert[k].signal==id && (n57_alert(m,now)>>k&1u))warn="  AVISO";
  snprintf(line,sizeof line,"%s: %s%s",n57_definition[id].name,value,warn);
  if(b->peaks && id!=N57_REGEN && m->peak_valid[id]){
   number(b,id,m->peaks[id],most,sizeof most);
   snprintf(line,sizeof line,"%s: %s  (max. %s)%s",n57_definition[id].name,value,most,warn);
  }
  put(l,0,0,N57_BMW_PEAKS,0,line);
 }
 if(!shown && m->available)put(l,0,0,N57_BMW_NONE,0,"Este motor no da estos valores");
 if(!m->available || strcmp(m->status,READY_TEXT))put(l,0,0,N57_BMW_NONE,0,m->status);
}
/* Long lists go in parts: CFW takes up to 32 rows. */
static void part(List *l,unsigned total,char text[][64],unsigned action)
{
 unsigned i,end;N57Bmw *b=l->b;
 if(b->offset>=total)b->offset=0;
 end=b->offset+PAGE_ITEMS<total?b->offset+PAGE_ITEMS:total;
 for(i=b->offset;i<end;i++)put(l,0,0,action,i+1u,text[i]);
 if(end<total)put(l,0,0,N57_BMW_NEXT,0,"Siguiente");
 if(b->offset)put(l,0,0,N57_BMW_PREVIOUS,0,"Anterior");
}
static void faults(List *l)
{
 N57Bmw *b=l->b;N57Model *m=&b->m;
 if(m->opened_fault){
  put(l,0,0,N57_BMW_BACK,0,"\xc2\xab Volver");
  put(l,0,0,N57_BMW_NONE,0,m->dtc[m->opened_fault-1]);
  if(m->freeze_count)part(l,m->freeze_count,m->freeze,N57_BMW_NONE);
  else put(l,0,0,N57_BMW_NONE,0,"Leyendo detalle...");
  return;
 }
 if(!m->available){put(l,0,0,N57_BMW_NONE,0,m->status);return;}
 if(m->live_only){put(l,0,0,N57_BMW_NONE,0,"Averias de este motor: usa BMW Diagnostics");return;}
 put(l,0,0,N57_BMW_READ,0,b->client.pending.id && !b->client.freeze && !m->dtc_count?"Leyendo...":"Leer averias");
 part(l,m->dtc_count,m->dtc,N57_BMW_FAULT);
}
static void settings(List *l)
{
 N57Bmw *b=l->b;N57Model *m=&b->m;unsigned i;char line[96];
 if(!b->loaded){put(l,0,0,N57_BMW_NONE,0,m->status);return;}
 put(l,2,m->units_cv,N57_BMW_UNIT,1,"Potencia: CV");
 put(l,2,!m->units_cv,N57_BMW_UNIT,0,"Potencia: kW");
 for(i=0;i<3;i++){
  if(m->available && !(m->available & N57_BIT(alert[i].signal)))continue;
  put(l,1,m->limits[i]>0,N57_BMW_ALERT,i,alert[i].name);
  if(m->limits[i]>0){
   snprintf(line,sizeof line,i==2?"   Desde %.2f bar":"   Desde %.0f \xc2\xb0""C",m->limits[i]);
   put(l,0,0,N57_BMW_LIMIT,i,line);
  }
 }
 put(l,1,m->secondary,N57_BMW_BANK,0,"Segunda centralita de motor");
 put(l,1,m->logging,N57_BMW_LOG,0,"Registro CSV");
 put(l,0,0,N57_BMW_EXPORT,0,"Exportar registros a USB");
 put(l,0,0,N57_BMW_RESET,0,"Reiniciar maximos de sesion");
 put(l,0,0,N57_BMW_IMPORT,0,"Importar pantallas del USB");
 if(m->screens_note[0]){snprintf(line,sizeof line,"   %s",m->screens_note);put(l,0,0,N57_BMW_NONE,0,line);}
 if(n57_setting_visible(m,10))put(l,0,0,N57_BMW_STOCK,0,"Volver a las pantallas de serie");
 put(l,0,0,N57_BMW_NONE,0,m->identity);
 put(l,0,0,N57_BMW_NONE,0,m->status);
}
unsigned n57_bmw_rows(N57Bmw *b,N57BmwRow rows[N57_BMW_ROWS],uint32_t now,int *form)
{
 List l;
 memset(rows,0,N57_BMW_ROWS*sizeof *rows);
 l.b=b;l.row=rows;l.count=0;l.form=0;
 n57_derive(&b->m,now);
 if(b->page==N57_DIAG_PAGE)faults(&l);
 else if(b->page==N57_SETTINGS)settings(&l);
 else values(&l,now);
 *form=l.form;return l.count;
}
int n57_bmw_select(N57Bmw *b,unsigned action,unsigned arg)
{
 N57Model *m=&b->m;
 switch(action){
 case N57_BMW_BACK:m->opened_fault=m->fault_index=0;b->offset=0;break;
 case N57_BMW_NEXT:b->offset+=PAGE_ITEMS;break;
 case N57_BMW_PREVIOUS:b->offset=b->offset>PAGE_ITEMS?b->offset-PAGE_ITEMS:0;break;
 case N57_BMW_PEAKS:b->peaks=!b->peaks;break;
 case N57_BMW_READ:m->fault_index=0;if(!n57_client_command(m,&b->client,N57_CMD_DTC))b->offset=0;break;
 case N57_BMW_FAULT:
  m->fault_index=arg;
  if(arg && arg<=m->dtc_count && !n57_client_command(m,&b->client,N57_CMD_DTC))b->offset=0;
  break;
 case N57_BMW_LOG:n57_client_command(m,&b->client,N57_CMD_LOG);break;
 case N57_BMW_EXPORT:n57_client_command(m,&b->client,N57_CMD_EXPORT);break;
 case N57_BMW_RESET:memset(m->peak_valid,0,sizeof m->peak_valid);break;
 case N57_BMW_UNIT:if(!b->loaded)break;m->units_cv=arg!=0;return 1;
 case N57_BMW_ALERT:if(!b->loaded || arg>2)break;m->limits[arg]=m->limits[arg]>0?0:alert[arg].start;return 1;
 case N57_BMW_LIMIT:
  if(!b->loaded || arg>2)break;
  m->limits[arg]+=alert[arg].step;
  if(m->limits[arg]>alert[arg].max+0.001)m->limits[arg]=alert[arg].min;
  return 1;
 case N57_BMW_BANK:m->secondary=!m->secondary;n57_client_bank(m);strcpy(m->status,"Identificando ECU");break;
 default:break;
 }
 return 0;
}
