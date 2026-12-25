#ifndef N57_PLACE_H
#define N57_PLACE_H
#include "core.h"
/* Position and speed that the CIC sends to its apps (CICFW_DATA_LOCATION and CICFW_DATA_SPEED), for the CSV log.
 * bytes is the raw Parcel. 0 = a value; -1 = none yet or not understood. */
int n57_place_position(const unsigned char *bytes,unsigned size,int32_t *lat,int32_t *lon); /* 2^32 = 360 degrees */
int n57_place_speed(const unsigned char *bytes,unsigned size,double *kmh);
/* Packets of the view for the collector: POS and SPEED. 1 = it was one of them. */
int n57_place_read(N57Model *m,const char *packet,uint32_t now);
#endif
