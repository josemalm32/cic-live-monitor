#include "n57/screens.h"
#include <string.h>
static const char *const key[N57_DPF_DIFF_FLT]={
 "rpm","coolant","oil","map","baro","torque","boost_target","rail","rail_target","iat","maf","injection",
 "egt","egt_dpf","dpf_diff","soot","ash","regen","regen_distance","pedal","corr1","corr2","corr3","corr4",
 "corr5","corr6","ignition","lambda1","lambda2","throttle","wastegate","fuel_low","boost","power"
};
const char *n57_signal_key(unsigned id){return id<N57_DPF_DIFF_FLT?key[id]:NULL;}
int n57_signal_find(const char *name)
{
 unsigned i;
 for(i=0;i<N57_DPF_DIFF_FLT;i++)if(!strcmp(key[i],name))return (int)i;
 return -1;
}
const char *n57_screens_error(int code)
{
 static const char *const why[N57_SCREENS_ERRORS]={
  "correcto","fichero demasiado grande","no es un fichero de pantallas","palabra desconocida","valor desconocido",
  "numero incorrecto","fuera de la pantalla","encima de otro elemento","escala incorrecta","demasiados elementos",
  "titulo incorrecto","falta contenido","linea fuera de lugar"
 };
 return why[code>=0 && code<N57_SCREENS_ERRORS?code:N57_SCREENS_HEADER];
}
static const struct {const char *name;unsigned char w,h;} kinds[N57_W_KINDS]={
 {"gauge",3,3},{"number",2,1},{"bar",2,1},{"shift",3,1},{"chart",4,2},{"text",1,1}
};
#define TOKENS 16u
typedef struct {char *at[TOKENS];unsigned quoted,count;} Line;
/* Plain decimals only: no exponent, NaN, infinity or locale. */
static int number(const char *s,double *out)
{
 double v=0,scale=1;int minus=*s=='-',digits=0;
 if(minus)s++;
 for(;*s>='0' && *s<='9';s++){v=v*10+(*s-'0');if(++digits>9)return -1;}
 if(*s=='.')for(s++;*s>='0' && *s<='9';s++){scale/=10;v+=(*s-'0')*scale;if(++digits>15)return -1;}
 if(*s || !digits)return -1;
 *out=minus?-v:v;return 0;
}
static int cell(const char *s,unsigned char *out)
{
 double v;
 if(strchr(s,'.') || number(s,&v) || v<0 || v>99)return -1;
 *out=(unsigned char)v;return 0;
}
static int color(const char *s,unsigned *out)
{
 unsigned v=0,i;
 for(i=0;i<6;i++){
  char c=s[i];
  if(c>='0' && c<='9')v=v*16+(unsigned)(c-'0');
  else if(c>='a' && c<='f')v=v*16+(unsigned)(c-'a')+10;
  else if(c>='A' && c<='F')v=v*16+(unsigned)(c-'A')+10;
  else return -1;
 }
 *out=v;return s[6]?-1:0;
}
static int utf8(const char *s)
{
 const unsigned char *b=(const unsigned char*)s;
 while(*b){
  unsigned n=*b<0x80?0u:*b>=0xc2 && *b<0xe0?1u:*b>=0xe0 && *b<0xf0?2u:*b>=0xf0 && *b<0xf5?3u:9u;
  if(n==9u || *b<0x20 || *b==0x7f)return -1;
  if((*b==0xe0 && b[1]<0xa0) || (*b==0xed && b[1]>0x9f) || (*b==0xf0 && b[1]<0x90) || (*b==0xf4 && b[1]>0x8f))return -1;
  for(b++;n--;b++)if((*b&0xc0)!=0x80)return -1;
 }
 return 0;
}
static int title(const Line *l,unsigned at,char *out,size_t cap,int ascii)
{
 const char *s;size_t i,n,seen=0;
 if(at>=l->count || !(l->quoted>>at&1u))return -1;
 s=l->at[at];n=strlen(s);
 if(!n || n>=cap || utf8(s))return -1;
 for(i=0;i<n;i++){
  if(ascii && (unsigned char)s[i]>=0x80)return -1;
  if(s[i]!=' ')seen=1;
 }
 if(!seen)return -1;
 memcpy(out,s,n+1);return 0;
}
static int split(char *s,Line *l)
{
 l->count=l->quoted=0;
 for(;;){
  while(*s==' ' || *s=='\t')s++;
  if(!*s || *s=='#')return 0;
  if(l->count==TOKENS)return N57_SCREENS_MANY;
  if(*s=='"'){
   l->quoted|=1u<<l->count;l->at[l->count++]=++s;
   while(*s && *s!='"')s++;
   if(!*s)return N57_SCREENS_TITLE;
   *s++=0;
   if(*s && *s!=' ' && *s!='\t')return N57_SCREENS_TITLE;
  }else {
   l->at[l->count++]=s;
   while(*s && *s!=' ' && *s!='\t')s++;
   if(*s)*s++=0;
  }
 }
}
static int signals(char *s,N57Widget *w,unsigned most)
{
 for(;;){
  char *comma=strchr(s,',');int id;unsigned i;
  if(comma)*comma=0;
  id=n57_signal_find(s);
  if(id<0)return N57_SCREENS_SIGNAL;
  if(w->count==most)return N57_SCREENS_MANY;
  for(i=0;i<w->count;i++)if(w->signal[i]==(unsigned)id)return N57_SCREENS_SIGNAL;
  w->signal[w->count++]=(unsigned char)id;
  if(!comma)return 0;
  s=comma+1;
 }
}
static int option(char *s,N57Widget *w,unsigned *given)
{
 static const char *const names[]={"min","max","z1","z2","color"};
 char *value=strchr(s,'=');unsigned i;double v;
 if(!value)return N57_SCREENS_WORD;
 *value++=0;
 for(i=0;i<5;i++)if(!strcmp(s,names[i]))break;
 if(i==5 || *given>>i&1u)return N57_SCREENS_WORD;
 *given|=1u<<i;
 if(i==4){w->colored=1;return color(value,&w->color)?N57_SCREENS_NUMBER:0;}
 if(w->kind!=N57_W_GAUGE && w->kind!=N57_W_BAR && w->kind!=N57_W_SHIFT)return N57_SCREENS_WORD;
 if(i>1 && w->kind==N57_W_BAR)return N57_SCREENS_WORD;
 if(number(value,&v) || v<-100000 || v>100000)return N57_SCREENS_NUMBER;
 if(!i)w->min=(float)v;else if(i==1)w->max=(float)v;else w->zone[i-2]=(float)v;
 return 0;
}
static int widget(Line *l,unsigned kind,N57UserPage *p)
{
 N57Widget *w=p->widget+p->count,*o;unsigned at=1,given=0,i,same=0;int rc;
 if(p->count==N57_USER_WIDGETS)return N57_SCREENS_MANY;
 memset(w,0,sizeof *w);w->kind=(unsigned char)kind;
 if(l->count<6)return N57_SCREENS_EMPTY;
 if(kind==N57_W_TEXT){if(title(l,at,w->text,sizeof w->text,1))return N57_SCREENS_TITLE;}
 else if((rc=signals(l->at[at],w,kind==N57_W_CHART?3u:1u))!=0)return rc;
 if(cell(l->at[2],&w->x) || cell(l->at[3],&w->y) || cell(l->at[4],&w->w) || cell(l->at[5],&w->h))return N57_SCREENS_NUMBER;
 if(w->w<kinds[kind].w || w->h<kinds[kind].h || w->x+w->w>(int)N57_GRID_COLS || w->y+w->h>(int)N57_GRID_ROWS)return N57_SCREENS_PLACE;
 for(at=6;at<l->count;at++)if((rc=option(l->at[at],w,&given))!=0)return rc;
 if((given&1u) && !(given&2u))return N57_SCREENS_RANGE;
 if(given&2u){if(w->min>=w->max)return N57_SCREENS_RANGE;w->ranged=1;}
 if(given&12u){
  if((given&14u)!=14u || w->zone[0]<w->min || w->zone[1]<w->zone[0] || w->zone[1]>w->max)return N57_SCREENS_RANGE;
  w->zoned=1;
 }
 for(i=0;i<p->count;i++){
  o=p->widget+i;same+=o->kind==kind;
  if(w->x<o->x+o->w && o->x<w->x+w->w && w->y<o->y+o->h && o->y<w->y+w->h)return N57_SCREENS_OVERLAP;
 }
 if((kind==N57_W_GAUGE && same>=N57_USER_GAUGES) || (kind==N57_W_CHART && same) || (kind==N57_W_SHIFT && same))return N57_SCREENS_MANY;
 p->count++;return 0;
}
static int stock(const Line *l,N57Screens *s)
{
 static const char *const names[]={"drive","engine","dpf","charts"};
 static const char *const titles[]={"Conduccion","Motor","DPF","Graficas"};
 N57UserPage *p=s->page+s->pages;unsigned i,j;
 if(l->count!=2)return N57_SCREENS_WORD;
 for(i=0;i<4;i++)if(!strcmp(l->at[1],names[i]))break;
 if(i==4)return N57_SCREENS_WORD;
 for(j=0;j<s->pages;j++)if(s->page[j].stock && s->page[j].page==i)return N57_SCREENS_MANY;
 if(s->pages==N57_USER_PAGES)return N57_SCREENS_MANY;
 p->stock=1;p->page=(unsigned char)i;strcpy(p->title,titles[i]);s->pages++;return 0;
}
static int alert(const Line *l,N57Screens *s)
{
 static const char *const names[]={"coolant","oil","boost"};
 unsigned i;double v,most;
 if(l->count!=3)return N57_SCREENS_WORD;
 for(i=0;i<3;i++)if(!strcmp(l->at[1],names[i]))break;
 if(i==3)return N57_SCREENS_SIGNAL;
 most=i==2?4.0:180.0;
 if(number(l->at[2],&v))return N57_SCREENS_NUMBER;
 if(v<0 || v>most)return N57_SCREENS_RANGE;
 if(s->alerts>>i&1u)return N57_SCREENS_MANY;
 s->alerts|=1u<<i;s->alert[i]=v;return 0;
}
enum Where {OUTSIDE,IN_PAGE,IN_LIST};
/* The block before the current line must have something in it. */
static int hollow(const N57Screens *s,int where)
{
 return (where==IN_PAGE && !s->page[s->pages-1].count) || (where==IN_LIST && !s->list[s->lists-1].count);
}
static int command(Line *l,N57Screens *s,int *where)
{
 const char *word=l->at[0];unsigned i;int rc;
 if(l->quoted&1u)return N57_SCREENS_WORD;
 for(i=0;i<N57_W_KINDS;i++)if(!strcmp(word,kinds[i].name))
  return *where==IN_PAGE?widget(l,i,s->page+s->pages-1):N57_SCREENS_ORDER;
 if(!strcmp(word,"value")){
  N57UserList *t;int id;
  if(*where!=IN_LIST)return N57_SCREENS_ORDER;
  t=s->list+s->lists-1;
  if(l->count!=2)return N57_SCREENS_WORD;
  if((id=n57_signal_find(l->at[1]))<0)return N57_SCREENS_SIGNAL;
  if(t->count==N57_USER_VALUES)return N57_SCREENS_MANY;
  t->signal[t->count++]=(unsigned char)id;return 0;
 }
 if(hollow(s,*where))return N57_SCREENS_EMPTY;
 if(!strcmp(word,"page")){
  if(s->pages==N57_USER_PAGES)return N57_SCREENS_MANY;
  if(l->count!=2 || title(l,1,s->page[s->pages].title,N57_TITLE,1))return N57_SCREENS_TITLE;
  s->pages++;*where=IN_PAGE;return 0;
 }
 if(!strcmp(word,"list")){
  if(s->lists==N57_USER_LISTS)return N57_SCREENS_MANY;
  if(l->count!=2 || title(l,1,s->list[s->lists].title,N57_LIST_TITLE,0))return N57_SCREENS_TITLE;
  s->lists++;*where=IN_LIST;return 0;
 }
 rc=!strcmp(word,"stock")?stock(l,s):!strcmp(word,"alert")?alert(l,s):N57_SCREENS_WORD;
 *where=OUTSIDE;return rc;
}
int n57_screens_parse(const char *text,size_t size,N57Screens *out,unsigned *line)
{
 size_t at=0;unsigned n=0;int rc=0,where=OUTSIDE,header=0;
 memset(out,0,sizeof *out);*line=1;
 if(size>N57_SCREENS_BYTES)return N57_SCREENS_BIG;
 if(size>=3 && !memcmp(text,"\xef\xbb\xbf",3))at=3;
 while(at<size && !rc){
  char row[256];size_t from=at;Line l;
  while(at<size && text[at]!='\n')at++;
  *line=++n;
  {size_t len=at-from;
   if(at<size)at++;
   if(len && text[from+len-1]=='\r')len--;
   if(len>=sizeof row || memchr(text+from,0,len)){rc=header?N57_SCREENS_WORD:N57_SCREENS_HEADER;break;}
   memcpy(row,text+from,len);row[len]=0;}
  if((rc=split(row,&l))!=0){if(!header)rc=N57_SCREENS_HEADER;break;}
  if(!l.count)continue;
  if(!header){
   if(l.count!=2 || strcmp(l.at[0],"LIVESCREENS") || strcmp(l.at[1],"1"))rc=N57_SCREENS_HEADER;
   header=1;continue;
  }
  rc=command(&l,out,&where);
 }
 if(!rc && !header)rc=N57_SCREENS_HEADER;
 if(!rc && (hollow(out,where) || (!out->pages && !out->lists && !out->alerts)))rc=N57_SCREENS_EMPTY;
 if(rc)memset(out,0,sizeof *out);
 return rc;
}
