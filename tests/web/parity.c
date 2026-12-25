/* The same steps as parity.test.mjs, on this computer. Prints a hash of every picture. */
#include "../../web/wasm/live.c"
int main(int argc,char **argv)
{
 static const int widths[]={1280,800};unsigned w,p,s;FILE *f;size_t n;
 if(argc!=2 || !(f=fopen(argv[1],"rb")))return 1;
 n=fread(live_text(),1,live_text_size(),f);fclose(f);
 for(w=0;w<2;w++){
  if(live_open(widths[w]) || live_load((unsigned)n))return 1;
  for(p=0;p<10;p++){
   unsigned long h=2166136261UL;unsigned i;
   live_language((int)p&1);live_page(p);
   for(s=0;s<60;s++){live_drive(s*1000u);live_draw(s*1000u);}
   for(i=0;i<(unsigned)widths[w]*480u*4u;i++)h=((h^live_pixels()[i])*16777619UL)&0xffffffffUL;
   printf("%d %u %08lx\n",widths[w],live_shown(),h);
  }
 }
 return 0;
}
