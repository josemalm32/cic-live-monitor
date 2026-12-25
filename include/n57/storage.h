#ifndef N57_STORAGE_H
#define N57_STORAGE_H
#include "core.h"
/* Settings and CSV logs in the data folder CFW gives the app: session-<number>.csv and logs.txt, which
 * holds the first and last number, since an app cannot list its folder. */
typedef struct {
 int open,failed;
 unsigned first,index,bytes,older,limit,total; /* older: bytes of the files before index */
 unsigned used;char text[8192];                /* rows not written yet */
} N57Log;
int n57_settings_load(N57Model *m);
int n57_settings_save(const N57Model *m);
int n57_log_open(N57Log *log,unsigned file_limit,unsigned total_limit);
int n57_log_write(N57Log *log,const N57Model *m,uint32_t now);
/* One "time,error,<result>,<request>,0,0" row: why the ECU did not give a value. Written with the next values. */
int n57_log_error(N57Log *log,uint32_t now,const char *result,const char *request);
void n57_log_close(N57Log *log);
int n57_log_export(void); /* every log to the USB drive */
#endif
