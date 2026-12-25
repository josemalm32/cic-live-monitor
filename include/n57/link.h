#ifndef N57_LINK_H
#define N57_LINK_H
#include "core.h"
/* The collector is a CFW job; the views run on the app thread. They share nothing but these two
 * queues of text packets ("N57/1 ..."), so a view shows only what the collector published. */
enum {N57_TO_VIEW,N57_TO_COLLECTOR};
int n57_link_send(int to,const char *packet);          /* 0 queued, -1 full: try again later */
int n57_link_recv(int to,char packet[N57_WIRE_MAX]);   /* its length, 0 = none */
void n57_link_clear(void);
void n57_collect(void *);                              /* the job: runs until n57_collect_run(0) */
void n57_collect_run(int on);
int n57_collect_wanted(void);
#endif
