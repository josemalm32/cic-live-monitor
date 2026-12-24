/* Diagnosis through the shared service of CFW (cfwdiagd, third_party/cfw-diag/cicfw/diagc.h), attached to
 * N57Session through N57TransportOps. The service owns the only MOIP session of the CIC, finds the tester
 * that reaches the engine, paces the requests and discards late replies. */
#include "n57/diag.h"
#include "cicfw/diagc.h"
#include <stdio.h>
#include <string.h>

static CicFwDiagClient client;
static int prepared;
static CicFwDiagReply reply;

static void say(const char *what)
{
 fprintf(stderr,"[diag] %s%s%.*s\n",what,reply.size?": ":"",(int)reply.size,(const char*)reply.bytes);
}
static int shared_query(void *ctx,unsigned target,const N57Step *steps,unsigned count,unsigned timeout_ms,N57DiagFrame *f)
{
 CicFwDiagStep step[CICFW_DIAGC_STEPS];unsigned i;int rc;
 (void)ctx;
 if(!count || count>CICFW_DIAGC_STEPS)return -1;
 for(i=0;i<count;i++){
  step[i].bytes=steps[i].request;step[i].size=steps[i].size;
  if(n57_diag_trace)n57_diag_trace("tx",steps[i].request,steps[i].size);
 }
 rc=cicfw_diagc_query(&client,target,step,count,0,timeout_ms,&reply);
 if(rc==2)return 0;
 if(rc<0){
  say(reply.nrc==CICFW_DIAGC_NO_SERVICE?"shared diagnosis service not available":"request failed");
  return reply.nrc==CICFW_DIAGC_MOST?N57_RECEIVE_ERROR:-1;
 }
 if(!reply.size || reply.size>N57_DIAG_BYTES)return -1;
 if(n57_diag_trace)n57_diag_trace("rx",reply.bytes,reply.size);
 f->size=reply.size;memcpy(f->bytes,reply.bytes,reply.size);
 return 1;
}
static void shared_close(void *ctx){(void)ctx;cicfw_diagc_close(&client);}
static const N57TransportOps ops={0,0,shared_close,shared_query};

int n57_session_open_shared(N57Session *s,unsigned target,const volatile int *cancel)
{
 static char shown[CICFW_DIAG_MAX+1];
 n57_session_close(s);
 if(!prepared){cicfw_diagc_init(&client);prepared=1;}
 client.cancel=cancel;
 if(cicfw_diagc_ready(&client,&reply)){
  say(reply.nrc==CICFW_DIAGC_NO_SERVICE?"shared diagnosis service not available":"open failed");
  cicfw_diagc_close(&client);return -1;
 }
 if(strlen(shown)!=reply.size || memcmp(shown,reply.bytes,reply.size)){ /* how the route was found, once per change */
  memcpy(shown,reply.bytes,reply.size);shown[reply.size]=0;say("connected");
 }
 /* The service chooses the tester: only the ECU address matters here. */
 if(n57_session_attach(s,&ops,&client,target,target==CICFW_DIAG_TESTER?1u:CICFW_DIAG_TESTER)){cicfw_diagc_close(&client);return -1;}
 return 0;
}
