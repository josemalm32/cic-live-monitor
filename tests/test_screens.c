#include "n57/screens.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static N57Screens s;
#define H "LIVESCREENS 1\n"
#define P H "page \"A\"\n"
static void bad(const char *text,int code,unsigned at)
{
 unsigned line=0;int rc=n57_screens_parse(text,strlen(text),&s,&line);
 if(rc!=code || line!=at){fprintf(stderr,"%s\n-> %d (%s) line %u, expected %d line %u\n",text,rc,n57_screens_error(rc),line,code,at);abort();}
 assert(!s.pages && !s.lists && !s.alerts);
}
static void good(const char *text)
{
 unsigned line=0;int rc=n57_screens_parse(text,strlen(text),&s,&line);
 if(rc){fprintf(stderr,"%s\n-> %d (%s) line %u\n",text,rc,n57_screens_error(rc),line);abort();}
}
int main(void)
{
 static const char full[]="\xef\xbb\xbf" "LIVESCREENS 1\r\n# comment\r\nalert coolant 110\r\nalert boost 1.8\r\n"
  "page \"Pista\"\r\ngauge rpm 0 0 4 5 min=0 max=5000 z1=3500 z2=4500\r\nnumber oil 4 0 2 2 color=ff5a5a\r\n"
  "bar boost 4 2 4 2 min=0 max=2.5\r\nshift rpm 0 5 12 1 max=5000\r\nchart rpm,boost,oil 8 0 4 5\r\n"
  "text \"Mi # coche\" 4 4 4 1\r\nstock engine\r\nlist \"Presi\xc3\xb3n\"\r\nvalue rpm\r\nvalue coolant # last\r\n";
 unsigned i,line;size_t n;
 good(full);
 assert(s.pages==2 && s.lists==1 && s.alerts==5 && s.alert[0]==110 && s.alert[2]==1.8);
 assert(!s.page[0].stock && s.page[0].count==6 && !strcmp(s.page[0].title,"Pista"));
 assert(s.page[0].widget[0].zoned && s.page[0].widget[0].max==5000 && s.page[0].widget[0].zone[1]==4500);
 assert(s.page[0].widget[1].color==0xff5a5a && s.page[0].widget[1].signal[0]==N57_OIL && !s.page[0].widget[1].ranged);
 assert(s.page[0].widget[2].max==2.5f && s.page[0].widget[4].count==3 && s.page[0].widget[4].signal[1]==N57_BOOST);
 assert(!strcmp(s.page[0].widget[5].text,"Mi # coche"));
 assert(s.page[1].stock && s.page[1].page==N57_ENGINE);
 assert(s.list[0].count==2 && s.list[0].signal[1]==N57_COOLANT);
 for(i=0;i<N57_SIGNALS;i++){const char *k=n57_signal_key(i);assert(i<N57_DPF_DIFF_FLT?n57_signal_find(k)==(int)i:!k);}
 assert(n57_signal_find("")<0);
 bad("",N57_SCREENS_HEADER,1);bad("hello\n",N57_SCREENS_HEADER,1);bad("LIVESCREENS 2\n",N57_SCREENS_HEADER,1);
 bad(H,N57_SCREENS_EMPTY,1);bad(H "\npages \"A\"\n",N57_SCREENS_WORD,3);
 bad(P,N57_SCREENS_EMPTY,2);bad(P "stock engine\n",N57_SCREENS_EMPTY,3);bad(H "list \"a\"\n",N57_SCREENS_EMPTY,2);
 bad(P "number speed 0 0 2 1\n",N57_SCREENS_SIGNAL,3);bad(P "chart rpm,rpm 0 0 4 2\n",N57_SCREENS_SIGNAL,3);
 bad(P "number rpm,oil 0 0 2 1\n",N57_SCREENS_MANY,3);bad(P "chart rpm, 0 0 4 2\n",N57_SCREENS_SIGNAL,3);
 bad(P "number rpm 0 0 x 1\n",N57_SCREENS_NUMBER,3);bad(P "number rpm 0 0 2.0 1\n",N57_SCREENS_NUMBER,3);
 bad(P "number rpm 0 0 2\n",N57_SCREENS_EMPTY,3);bad(P "number rpm -1 0 2 1\n",N57_SCREENS_NUMBER,3);
 bad(P "number rpm 11 0 2 1\n",N57_SCREENS_PLACE,3);bad(P "gauge rpm 0 0 2 2\n",N57_SCREENS_PLACE,3);
 bad(P "number rpm 0 0 2 2\nnumber oil 1 1 2 1\n",N57_SCREENS_OVERLAP,4);
 bad(P "gauge rpm 0 0 3 3 min=5 max=5\n",N57_SCREENS_RANGE,3);bad(P "gauge rpm 0 0 3 3 min=5\n",N57_SCREENS_RANGE,3);
 bad(P "gauge rpm 0 0 3 3 max=nan\n",N57_SCREENS_NUMBER,3);bad(P "gauge rpm 0 0 3 3 max=1e3\n",N57_SCREENS_NUMBER,3);
 bad(P "gauge rpm 0 0 3 3 z1=1 z2=2\n",N57_SCREENS_RANGE,3);bad(P "gauge rpm 0 0 3 3 max=9 z1=3 z2=2\n",N57_SCREENS_RANGE,3);
 bad(P "number rpm 0 0 2 1 max=5\n",N57_SCREENS_WORD,3);bad(P "gauge rpm 0 0 3 3 max=5 max=6\n",N57_SCREENS_WORD,3);
 bad(P "number rpm 0 0 2 1 color=fff\n",N57_SCREENS_NUMBER,3);
 bad(P "gauge rpm 0 0 3 3\ngauge oil 3 0 3 3\ngauge boost 6 0 3 3\n",N57_SCREENS_MANY,5);
 bad(H "number rpm 0 0 2 1\n",N57_SCREENS_ORDER,2);bad(H "value rpm\n",N57_SCREENS_ORDER,2);
 bad(H "stock engine\nstock engine\n",N57_SCREENS_MANY,3);bad(H "stock settings\n",N57_SCREENS_WORD,2);
 bad(H "page \"\"\n",N57_SCREENS_TITLE,2);bad(H "page \"\xc3\xb3\"\n",N57_SCREENS_TITLE,2);bad(H "page A\n",N57_SCREENS_TITLE,2);
 bad(H "page \"123456789012345678901234\"\n",N57_SCREENS_TITLE,2);bad(H "list \"\xff\"\n",N57_SCREENS_TITLE,2);
 bad(H "alert oil 200\n",N57_SCREENS_RANGE,2);bad(H "alert rpm 20\n",N57_SCREENS_SIGNAL,2);
 {
  static char big[N57_SCREENS_BYTES+2];memset(big,'\n',sizeof big);memcpy(big,H,sizeof H-1);
  assert(n57_screens_parse(big,sizeof big-1,&s,&line)==N57_SCREENS_BIG);
  memset(big,'x',sizeof big);memcpy(big,H,sizeof H-1);assert(n57_screens_parse(big,4000,&s,&line)==N57_SCREENS_WORD && line==2);
 }
 {
  char text[2048]=H;
  for(i=0;i<8;i++)strcat(text,"page \"A\"\nnumber rpm 0 0 2 1\n");
  good(text);strcat(text,"page \"B\"\n");bad(text,N57_SCREENS_MANY,18);
 }
 /* Cut files and damaged bytes: any result but no crash (run with a sanitizer on Linux). */
 for(n=0;n<sizeof full;n++){char *copy=malloc(n+1);memcpy(copy,full,n);n57_screens_parse(copy,n,&s,&line);free(copy);}
 srand(7);
 for(i=0;i<200000;i++){
  char copy[sizeof full];unsigned k;memcpy(copy,full,sizeof full);
  for(k=0;k<1u+(unsigned)rand()%6u;k++)copy[14+(unsigned)rand()%(sizeof full-15u)]=(char)(rand()%4?"0123456789 \"\n=.,-#"[rand()%18]:rand());
  if(!n57_screens_parse(copy,sizeof full-1,&s,&line)){
   unsigned p,w;
   assert(s.pages<=N57_USER_PAGES && s.lists<=N57_USER_LISTS);
   for(p=0;p<s.pages;p++)for(w=0;w<s.page[p].count;w++){
    const N57Widget *x=&s.page[p].widget[w];
    assert(x->x+x->w<=12 && x->y+x->h<=6 && (!x->ranged || x->min<x->max) && x->signal[0]<N57_DPF_DIFF_FLT);
   }
  }
 }
 puts("screens file ok");return 0;
}
