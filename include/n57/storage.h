#ifndef N57_STORAGE_H
#define N57_STORAGE_H
#include "core.h"
#include <stdio.h>
typedef struct {FILE *file;char dir[384];unsigned index,bytes,limit,total;int failed;} N57Log;
int n57_settings_load(const char *path,N57Model *m);
int n57_settings_save(const char *path,const N57Model *m);
int n57_log_open(N57Log *log,const char *dir,unsigned file_limit,unsigned total_limit);
int n57_log_write(N57Log *log,const N57Model *m,uint32_t now);
/* One "time,error,<result>,<request>,0,0" row: why the ECU did not give a value. */
int n57_log_error(N57Log *log,uint32_t now,const char *result,const char *request);
void n57_log_close(N57Log *log);
int n57_log_export(const char *dir,const char *usb_root);
#endif
