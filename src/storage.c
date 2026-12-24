#include "n57/storage.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#define mkdir_private(p) _mkdir(p)
#define unlink_file _unlink
#else
#include <unistd.h>
#define mkdir_private(p) mkdir(p,0700)
#define unlink_file unlink
#endif
#ifndef O_BINARY
#define O_BINARY 0
#endif

int n57_settings_load(const char *path,N57Model *m)
{
 FILE *f=fopen(path,"rb");unsigned version,cv,a,b,c,layout=0;char extra;double x=0,y=0,z=0;
 if(!f)return -1;
 if(fscanf(f,"N57SETTINGS %u\nunits_cv %u\nfavorites %u %u %u",&version,&cv,&a,&b,&c)!=5 ||
    (version<1 || version>3) || cv>1 || a>=N57_SIGNALS || b>=N57_SIGNALS || c>=N57_SIGNALS){fclose(f);return -1;}
 if(version>=2 && (fscanf(f,"\nlimits %lf %lf %lf",&x,&y,&z)!=3 ||
    x!=x || y!=y || z!=z || x<0 || x>180 || y<0 || y>180 || z<0 || z>4)){fclose(f);return -1;}
 if(version==3 && (fscanf(f,"\nlayout %u",&layout)!=1 || layout>=N57_LAYOUTS)){fclose(f);return -1;}
 if(fscanf(f," %c",&extra)==1){fclose(f);return -1;}
 fclose(f);m->units_cv=cv;m->favorites[0]=a;m->favorites[1]=b;m->favorites[2]=c;
 m->limits[0]=x;m->limits[1]=y;m->limits[2]=z;m->layout=layout;return 0;
}
int n57_settings_save(const char *path,const N57Model *m)
{
 char tmp[400];FILE *f;int ok;
 if(strlen(path)>sizeof tmp-5)return -1;
 snprintf(tmp,sizeof tmp,"%s.tmp",path);f=fopen(tmp,"wb");if(!f)return -1;
 ok=fprintf(f,"N57SETTINGS 3\nunits_cv %u\nfavorites %u %u %u\nlimits %.2f %.2f %.2f\nlayout %u\n",m->units_cv,
            m->favorites[0],m->favorites[1],m->favorites[2],m->limits[0],m->limits[1],m->limits[2],m->layout)>0;
 if(fclose(f))ok=0;
 if(!ok){unlink_file(tmp);return -1;}
#ifdef _WIN32
 /* Windows host tests; QNX rename atomically replaces within one filesystem. */
 { struct stat st;if(stat(path,&st)==0 && unlink_file(path))return -1; }
#endif
 return rename(tmp,path);
}
static int log_name(const char *name,unsigned *index)
{
 unsigned n;int used=0;
 if(sscanf(name,"session-%8u.csv%n",&n,&used)!=1 || used!=20 || name[used] || !n)return 0;
 *index=n;return 1;
}
static int scan(const char *dir,unsigned *total,unsigned *first,unsigned *last)
{
 DIR *d=opendir(dir);struct dirent *e;struct stat st;char path[448];unsigned id;
 if(!d)return -1;
 *total=0;*first=0;*last=0;
 while((e=readdir(d))!=NULL)if(log_name(e->d_name,&id)){
  snprintf(path,sizeof path,"%s/session-%08u.csv",dir,id);
  if(stat(path,&st) || !S_ISREG(st.st_mode) || st.st_size<0 || (double)st.st_size>100000000.0){closedir(d);return -1;}
  if(0xffffffffu-*total<(unsigned)st.st_size){closedir(d);return -1;}
  *total+=(unsigned)st.st_size;if(!*first || id<*first)*first=id;if(id>*last)*last=id;
 }
 closedir(d);return 0;
}
static int prune(N57Log *l)
{
 unsigned total,first,last;char path[448];
 for(;;){
  if(scan(l->dir,&total,&first,&last))return -1;
  if(total<=l->total)return 0;
  if(first==l->index || !first)return -1;
  snprintf(path,sizeof path,"%s/session-%08u.csv",l->dir,first);
  if(unlink_file(path))return -1;
 }
}
static int next_file(N57Log *l)
{
 char path[448];unsigned total,first,last;int fd;
 if(l->file){if(fclose(l->file)){l->file=NULL;return -1;}l->file=NULL;}
 if(scan(l->dir,&total,&first,&last) || last>=99999999u)return -1;
 l->index=last+1u;snprintf(path,sizeof path,"%s/session-%08u.csv",l->dir,l->index);
 fd=open(path,O_WRONLY|O_CREAT|O_EXCL|O_BINARY,0600);if(fd<0)return -1;
 l->file=fdopen(fd,"wb");if(!l->file){
#ifdef _WIN32
  _close(fd);
#else
  close(fd);
#endif
  return -1;
 }
 if(fputs("time_ms,signal,value,unit,source,quality\n",l->file)<0)return -1;
 l->bytes=(unsigned)strlen("time_ms,signal,value,unit,source,quality\n");
 return fflush(l->file) || prune(l)?-1:0;
}
int n57_log_open(N57Log *l,const char *dir,unsigned limit,unsigned total)
{
 memset(l,0,sizeof *l);
 if(strlen(dir)>=sizeof l->dir || limit<128 || limit>10000000u || total<limit || total>100000000u)return -1;
 strcpy(l->dir,dir);l->limit=limit;l->total=total;
 if(mkdir_private(dir) && errno!=EEXIST){l->failed=1;return -1;}
 if(next_file(l)){n57_log_close(l);l->failed=1;return -1;}return 0;
}
int n57_log_write(N57Log *l,const N57Model *m,uint32_t now)
{
 unsigned i;char row[160];int n;
 if(!l->file || l->failed)return -1;
 for(i=0;i<N57_SIGNALS;i++){
  unsigned q=n57_valid(m,i,now)?N57_VALID:N57_MISSING;
  if(q)n=snprintf(row,sizeof row,"%lu,%u,%.9g,%s,%u,%u\n",(unsigned long)now,i,
                 m->sample[i].value,n57_definition[i].unit,m->sample[i].source,q);
  else n=snprintf(row,sizeof row,"%lu,%u,,%s,%u,0\n",(unsigned long)now,i,n57_definition[i].unit,m->sample[i].source);
  if(n<0 || (size_t)n>=sizeof row)goto fail;
  if(l->bytes+(unsigned)n>l->limit && next_file(l))goto fail;
  if(fwrite(row,1,(size_t)n,l->file)!=(size_t)n)goto fail;
  l->bytes+=(unsigned)n;
 }
 if(fflush(l->file) || prune(l))goto fail;
 return 0;
fail:l->failed=1;n57_log_close(l);return -1;
}
int n57_log_error(N57Log *l,uint32_t now,const char *result,const char *request)
{
 char row[160];int n;
 if(!l->file || l->failed)return -1;
 n=snprintf(row,sizeof row,"%lu,error,%s,%s,0,0\n",(unsigned long)now,result,request);
 if(n<0 || (size_t)n>=sizeof row)return -1;
 if((l->bytes+(unsigned)n>l->limit && next_file(l)) || fwrite(row,1,(size_t)n,l->file)!=(size_t)n){
  l->failed=1;n57_log_close(l);return -1;
 }
 l->bytes+=(unsigned)n;return 0; /* flushed with the next values */
}
void n57_log_close(N57Log *l)
{
 if(l->file && fclose(l->file))l->failed=1;
 l->file=NULL;
}
int n57_log_export(const char *dir,const char *usb)
{
 char base[448],dest[480],src[448],target[528],buf[4096];unsigned attempt,id;
 DIR *d;struct dirent *e;int ok=0;
 if(strlen(dir)>380 || strlen(usb)>380)return -1;
 snprintf(base,sizeof base,"%s/N57_EXPORT",usb);
 if(mkdir_private(base) && errno!=EEXIST)return -1;
 for(attempt=1;attempt<10000;attempt++){
  snprintf(dest,sizeof dest,"%s/export-%08u",base,attempt);
  if(!mkdir_private(dest))break;
  if(errno!=EEXIST)return -1;
 }
 if(attempt==10000 || !(d=opendir(dir)))return -1;
 while((e=readdir(d))!=NULL)if(log_name(e->d_name,&id)){
  FILE *in,*out;size_t n;
  snprintf(src,sizeof src,"%s/session-%08u.csv",dir,id);
  snprintf(target,sizeof target,"%s/session-%08u.csv",dest,id);
  in=fopen(src,"rb");if(!in){ok=-1;break;}
  out=fopen(target,"wb");if(!out){fclose(in);ok=-1;break;}
  while((n=fread(buf,1,sizeof buf,in))>0)if(fwrite(buf,1,n,out)!=n){ok=-1;break;}
  if(ferror(in))ok=-1;
  if(fclose(in))ok=-1;
  if(fclose(out))ok=-1;
  if(ok)break;
 }
 closedir(d);return ok;
}
