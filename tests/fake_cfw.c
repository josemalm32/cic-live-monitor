#include "fake_cfw.h"
#include <cicfw/app.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
static CRITICAL_SECTION lock;static int made;
void cfw_lock(void){if(!made){InitializeCriticalSection(&lock);made=1;}EnterCriticalSection(&lock);}
void cfw_unlock(void){LeaveCriticalSection(&lock);}
uint32_t cfw_time_ms(void){return GetTickCount();}
void cfw_sleep_ms(uint32_t ms){Sleep(ms);}
#else
#include <pthread.h>
#include <time.h>
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
void cfw_lock(void){pthread_mutex_lock(&lock);}
void cfw_unlock(void){pthread_mutex_unlock(&lock);}
uint32_t cfw_time_ms(void)
{
 struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);
 return (uint32_t)t.tv_sec*1000u+(uint32_t)t.tv_nsec/1000000u;
}
void cfw_sleep_ms(uint32_t ms){struct timespec t;t.tv_sec=ms/1000;t.tv_nsec=(long)(ms%1000)*1000000L;nanosleep(&t,&t);}
#endif
char fake_folder[3][400]={".",".","."};
volatile int fake_cancelled;
int cfw_job_cancelled(void){return fake_cancelled;}
void cfw_log(const char *format,...)
{
 char line[400];va_list a;va_start(a,format);vsnprintf(line,sizeof line,format,a);va_end(a);
 fprintf(stderr,"%s\n",line);
}
static FILE *file(int where,const char *name,const char *mode)
{
 char path[480];snprintf(path,sizeof path,"%s/%s",fake_folder[where],name);return fopen(path,mode);
}
long cfw_file_size(int where,const char *name)
{
 long n;FILE *f=file(where,name,"rb");if(!f)return -1;
 fseek(f,0,SEEK_END);n=ftell(f);fclose(f);return n;
}
long cfw_file_read(int where,const char *name,uint32_t offset,void *buffer,uint32_t size)
{
 long n;FILE *f=file(where,name,"rb");if(!f)return -1;
 fseek(f,(long)offset,SEEK_SET);n=(long)fread(buffer,1,size,f);fclose(f);return n;
}
static int put(int where,const char *name,const char *mode,const void *bytes,uint32_t size)
{
 FILE *f=where==CFW_ASSET?0:file(where,name,mode);int ok;if(!f)return -1;
 ok=fwrite(bytes,1,size,f)==size;return fclose(f) || !ok?-1:0;
}
int cfw_file_write(int where,const char *name,const void *b,uint32_t n){return put(where,name,"wb",b,n);}
int cfw_file_append(int where,const char *name,const void *b,uint32_t n){return put(where,name,"ab",b,n);}
int cfw_file_remove(int where,const char *name)
{
 char path[480];snprintf(path,sizeof path,"%s/%s",fake_folder[where],name);return remove(path);
}
