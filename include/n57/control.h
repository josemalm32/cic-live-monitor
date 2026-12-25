#ifndef N57_CONTROL_H
#define N57_CONTROL_H
#include "core.h"
enum N57Operation {N57_OP_DTC=1,N57_OP_LOG,N57_OP_EXPORT};
typedef struct {uint32_t last;} N57Control;
typedef struct {uint32_t next,id,sent;char packet[N57_WIRE_MAX];} N57Pending;
int n57_command_begin(N57Pending *,unsigned op,unsigned arg);
int n57_command_ack(N57Pending *,const char *wire);
/* 1=new command, 2=duplicate/stale (ack only), -1=invalid. */
int n57_command_accept(N57Control *,const char *wire,uint32_t *id,unsigned *op,unsigned *arg);
int n57_dtc_allowed(int verified,int identified);
#endif
