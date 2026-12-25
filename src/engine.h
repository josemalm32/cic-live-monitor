/* Bind only compiled read definitions to protocol, target and BMW ECU ID.
 * External overrides still require the complete observed identity. */
typedef struct {
 unsigned address,kwp,diag;
 const char *variant,*name;
 unsigned diesel;
 const char *family,*definition;
} EngineDef;
#include "../profiles/ef.inc"

static const EngineDef *engine_lookup(const N57Response *r,unsigned address)
{
 unsigned kwp,diag,i,rank=0;
 const EngineDef *best=NULL;
 const unsigned char *b=r->bytes;
 char variant[9]="";
 if(r->size>=14 && b[0]==0x5a && b[1]==0x80){
  kwp=1;diag=b[10]*256u+b[11];
  snprintf(variant,5,"%02X%02X",b[12],b[13]);
  if(r->size>=16)snprintf(variant+4,5,"%02X%02X",b[14],b[15]);
 }else if(r->size==6 && !memcmp(b,"\x62\xf1\x50",3)){
  kwp=0;diag=b[3]*65536u+b[4]*256u+b[5];
 }else return NULL;
 for(i=0;i<sizeof engines/sizeof engines[0];i++){
  const EngineDef *e=engines+i;
  unsigned n=(unsigned)strlen(e->variant);
  if(e->address!=address || e->kwp!=kwp || e->diag!=diag || n<rank)continue;
  if(strcmp(e->variant,"*") && strncmp(variant,e->variant,n))continue;
  if(rank==n && best && strcmp(best->name,e->name))return NULL;
  best=e;rank=n;
 }
 if(best || !kwp)return best;
 /* KWP: like the EDIABAS group file, a newer diagnosis index of a known variant
    keeps the SGBD of the nearest lower index (e.g. MSD80/MSD81 list only 0000). */
 {
  unsigned near=0,found=0,pass;
  for(pass=0;pass<2;pass++)for(i=0;i<sizeof engines/sizeof engines[0];i++){
   const EngineDef *e=engines+i;unsigned n=(unsigned)strlen(e->variant);
   if(e->address!=address || !e->kwp || e->diag>diag || !strcmp(e->variant,"*") || strncmp(variant,e->variant,n))continue;
   if(!pass){if(!found || e->diag>near)near=e->diag;found=1;continue;}
   if(e->diag!=near)continue;
   if(best && strcmp(best->name,e->name))return NULL;
   best=e;
  }
 }
 return best;
}

static void engine_ident_profile(N57Profile *p,unsigned address,int kwp)
{
 memset(p,0,sizeof *p);
 p->target=address;p->version=kwp?3:2;p->tester=kwp?0xf7:0xf4;
}

static int engine_matches(const N57Profile *p,const N57Response *r)
{
 return p->verified && p->match_size && p->match_size==r->size && !memcmp(p->match,r->bytes,r->size);
}

/* where: CFW_DATA or CFW_ASSET. */
static int load_profile(int where,const char *name,N57Profile *p,char *error,size_t cap)
{
 static char text[32768];
 long n=cfw_file_read(where,name,0,text,sizeof text);
 if(n<=0 || (size_t)n>=sizeof text){
  memset(p,0,sizeof *p);snprintf(error,cap,"Perfil no disponible");return -1;
 }
 text[n]=0;
 return n57_profile_parse(text,p,error,cap);
}

static int engine_select(N57Profile *p,const N57Response *r,const EngineDef *e)
{
 static N57Profile candidate;
 char name[64],error[96];int i;
 if(engine_matches(p,r))return 1;
 if(!e || engine_lookup(r,p->target)!=e || (p->version==3)!=e->kwp)return 0;
 snprintf(name,sizeof name,"%s.profile",e->name);
 for(i=0;i<2;i++)
  if(!load_profile(i?CFW_ASSET:CFW_DATA,name,&candidate,error,sizeof error) &&
     candidate.target==p->target && candidate.tester==p->tester &&
     (candidate.version==3)==(p->version==3) && engine_matches(&candidate,r)){
   *p=candidate;return 1;
  }
 if(n57_profile_builtin(e->definition,&candidate) || !candidate.count ||
    candidate.target!=p->target || candidate.tester!=p->tester ||
    (candidate.version==3)!=e->kwp || strcmp(candidate.name,e->name))return 0;
 *p=candidate;
 return 1;
}

static unsigned engine_signals(const N57Profile *p,const EngineDef *e)
{
 unsigned i;N57Mask mask=0;
 for(i=0;i<p->count;i++)mask|=N57_BIT(p->reads[i].signal);
 /* Require filter-specific measurements, never just exhaust temperature. */
mask&=~N57_EXPORT_MASK;
 if(p->no_dpf || !e || !e->diesel || !(mask & N57_FILTER_MASK))
  mask&=~N57_RANGE(N57_EGT,N57_PEDAL);
 return mask;
}
