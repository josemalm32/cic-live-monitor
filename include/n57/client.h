#ifndef N57_CLIENT_H
#define N57_CLIENT_H
#include "control.h"
/* What a view needs to follow the collector: the graphic renderer and the BMW lists share it. */
typedef struct {N57Pending pending;uint32_t generation;unsigned freeze;} N57Client;
/* Applies a packet of the collector. Returns 1 when the ECU has just been identified. */
int n57_client_packet(N57Model *,N57Client *,const char *packet,size_t bytes);
/* N57_CMD_DTC (fault list, or detail of m->fault_index), N57_CMD_LOG or N57_CMD_EXPORT. 0 queued. */
int n57_client_command(N57Model *,N57Client *,int command);
/* Before reading the other engine ECU of the car: nothing of the previous one stays. */
void n57_client_bank(N57Model *);
#endif
