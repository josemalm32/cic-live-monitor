#include "n57/diag.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
static void pause_ms(unsigned n){Sleep(n);}
#else
#include <sys/select.h>
#include <sys/time.h>
static void pause_ms(unsigned n){struct timeval t;t.tv_sec=0;t.tv_usec=n*1000u;select(0,NULL,NULL,NULL,&t);}
#endif
typedef struct {
 N57DiagFrame frames[4];int results[4];unsigned count,at,sends,closes,receives;
 int send_result;unsigned char sent[128],requests[4][128];unsigned size,target,tester,delay,repeat;
 uint32_t sent_deadline,received_deadline[4];
} Backend;
static int send_(void *ctx,unsigned target,unsigned tester,const unsigned char *req,unsigned size,uint32_t deadline)
{
 Backend *b=ctx;if(b->sends<4)memcpy(b->requests[b->sends],req,size);
 ++b->sends;b->target=target;b->tester=tester;b->size=size;
 memcpy(b->sent,req,size);b->sent_deadline=deadline;return b->send_result;
}
static int receive_(void *ctx,N57DiagFrame *frame,uint32_t deadline)
{
 Backend *b=ctx;unsigned at=b->repeat?0:b->at++;++b->receives;
 if(b->delay)pause_ms(b->delay);
 if(at>=b->count)return 0;
 b->received_deadline[at]=deadline;*frame=b->frames[at];return b->results[at];
}
static void close_(void *ctx){Backend *b=ctx;++b->closes;}
static const N57TransportOps ops={send_,receive_,close_,NULL};
/* A transport that takes whole sequences: the answer of frames[0]. */
static int whole_(void *ctx,unsigned target,const N57Step *steps,unsigned count,unsigned timeout_ms,N57DiagFrame *frame)
{
 Backend *b=ctx;unsigned i;
 b->sends=count;b->target=target;b->delay=timeout_ms;
 for(i=0;i<count && i<4;i++)memcpy(b->requests[i],steps[i].request,steps[i].size);
 if(!b->count)return 0;
 *frame=b->frames[0];return b->results[0];
}
static const N57TransportOps whole={NULL,NULL,close_,whole_};
static const unsigned char req[]={0x22,0xf1,0x50},pre[]={0x62,0xf1,0x50};
static void add(Backend *b,unsigned source,unsigned target,const unsigned char *bytes,unsigned size)
{
 unsigned at=b->count++;assert(at<4);b->results[at]=1;
 b->frames[at].source=source;b->frames[at].target=target;b->frames[at].size=size;
 if(size<=N57_DIAG_BYTES)memcpy(b->frames[at].bytes,bytes,size);
}
static void start(N57Session *s,Backend *b)
{
 memset(b,0,sizeof *b);n57_session_init(s);assert(!n57_session_attach(s,&ops,b,0x12,0xf4));
}
static int query(N57Session *s,N57Response *r){return n57_session_query(s,req,3,pre,3,r);}
int main(void)
{
 N57Session s;Backend b,other;N57Response r;unsigned i;
 const unsigned char positive[]={0x62,0xf1,0x50,1,2,3};
 const unsigned char pending[]={0x7f,0x22,0x78},negative[]={0x7f,0x22,0x12};
 start(&s,&b);s.response_ms=37;s.pending_ms=51;s.total_ms=101;
 add(&b,0x13,0xf4,positive,6);add(&b,0x12,0xf5,positive,6);add(&b,0x12,0xf4,positive,6);
 assert(!query(&s,&r));assert(b.sends==1 && b.target==0x12 && b.tester==0xf4);
 assert(b.size==3 && !memcmp(b.sent,req,3));assert(r.size==6 && !memcmp(r.bytes,positive,6) && !r.ack);
 assert(b.sent_deadline==b.received_deadline[0]);assert(s.opened && !b.closes);
 n57_session_close(&s);n57_session_close(&s);assert(b.closes==1);

 start(&s,&b);s.response_ms=20;s.pending_ms=90;s.total_ms=40;
 add(&b,0x12,0xf4,pending,3);add(&b,0x12,0xf4,positive,6);
 assert(!query(&s,&r));assert((int32_t)(b.received_deadline[1]-b.sent_deadline)>=15);
 assert((int32_t)(b.received_deadline[1]-b.sent_deadline)<=20);n57_session_close(&s);
 start(&s,&b);add(&b,0x12,0xf4,negative,3);assert(query(&s,&r)==1 && r.nrc==0x12);
 assert(s.opened && !b.closes);n57_session_close(&s);

 for(i=0;i<6;i++){
  start(&s,&b);
  if(i==0)b.send_result=-1;
  if(i==1){b.results[0]=-1;b.count=1;}
  if(i==2){/* No frame: timeout/EOF. */}
  if(i==3)add(&b,0x12,0xf4,positive,2);
  if(i==4)add(&b,0x12,0xf4,positive,N57_DIAG_BYTES+1);
  if(i==5){b.results[0]=4;b.count=1;} /* Undocumented backend result is I/O. */
  assert(query(&s,&r)==(i==2?2:-1));assert(!s.opened && b.closes==1);
  n57_session_close(&s);assert(b.closes==1);
 }
 start(&s,&b);add(&b,0x12,0xf4,pre,3);assert(query(&s,&r)==-1 && b.closes==1);
 start(&s,&b);{unsigned char full[N57_DIAG_BYTES];memset(full,1,sizeof full);memcpy(full,pre,3);
  add(&b,0x12,0xf4,full,sizeof full);assert(!query(&s,&r) && r.size==sizeof full);}
 n57_session_close(&s);
 start(&s,&b);{const unsigned char wrong[]={0x62,0xf1,0x51,1};add(&b,0x12,0xf4,wrong,4);}
 assert(query(&s,&r)==-1 && b.closes==1);
 start(&s,&b);{const unsigned char write[]={0x2e,0xf1,0x50};
  assert(n57_session_query(&s,write,3,pre,3,&r)==-1);}
 assert(!b.sends && s.opened);n57_session_close(&s);

 start(&s,&b);s.response_ms=7;s.pending_ms=8;s.total_ms=9;memset(&other,0,sizeof other);
 {N57TransportOps bad=ops;bad.receive=NULL;
  assert(n57_session_attach(&s,&bad,&other,0x12,0xf4)==-1);assert(!b.closes && s.opened);}
 {N57TransportOps bad=ops;bad.send=NULL;assert(n57_session_attach(&s,&bad,&other,0x12,0xf4)==-1);
  bad=ops;bad.close=NULL;assert(n57_session_attach(&s,&bad,&other,0x12,0xf4)==-1);}
 assert(n57_session_attach(&s,NULL,&other,0x12,0xf4)==-1);
 assert(n57_session_attach(&s,&ops,&other,0,0xf4)==-1);
 assert(n57_session_attach(&s,&ops,&other,256,0xf4)==-1);
 assert(n57_session_attach(&s,&ops,&other,0x12,0x12)==-1);
 assert(n57_session_attach(&s,&ops,&other,0x12,0)==-1);
 assert(n57_session_attach(&s,&ops,&other,0x12,256)==-1);
 assert(!n57_session_attach(&s,&ops,&other,0x12,0xf4));assert(b.closes==1);
 assert(s.response_ms==7 && s.pending_ms==8 && s.total_ms==9);
 n57_session_close(&s);assert(other.closes==1);
 start(&s,&b);assert(n57_session_open(&s,0,0x12,0xf4)==-1 && b.closes==1 && !s.opened);

 start(&s,&b);s.response_ms=100;s.total_ms=5;b.delay=15;
 add(&b,0x13,0xf4,positive,6);add(&b,0x12,0xf4,positive,6);
 assert(query(&s,&r)==2 && b.receives==1 && b.closes==1);
 start(&s,&b);s.response_ms=100;s.pending_ms=100;s.total_ms=100;
 add(&b,0x13,0xf4,positive,6);b.repeat=1;
 assert(query(&s,&r)==-1 && b.receives==256 && b.closes==1);
 start(&s,&b);add(&b,0x12,0xf4,pending,3);b.repeat=1;
 assert(query(&s,&r)==-1 && b.receives==256 && b.closes==1);
 start(&s,&b);s.total_ms=0;assert(query(&s,&r)==2 && !b.sends && b.closes==1);

 start(&s,&b);{
  N57Profile p;double values[N57_PROFILE_READS];memset(&p,0,sizeof p);p.job_count=1;p.jobs[0].step_count=1;
  memcpy(p.jobs[0].steps[0].request,"\x2c\x03\xf3\x03",4);p.jobs[0].steps[0].size=4;
  memcpy(p.jobs[0].steps[0].prefix,"\x6c\x03\xf3\x03",4);p.jobs[0].steps[0].prefix_size=4;
  /* Invalid final read must reject the entire job before its preparatory request. */
  assert(n57_job_read(&s,&p,0,values,&r)==-1 && !b.sends);
  memcpy(p.jobs[0].read.request,req,3);p.jobs[0].read.size=3;
  memcpy(p.jobs[0].read.prefix,pre,3);p.jobs[0].read.prefix_size=3;
  p.jobs[0].step_count=2; /* Invalid later preparation also stops the first. */
  assert(n57_job_read(&s,&p,0,values,&r)==-1 && !b.sends);
  p.jobs[0].step_count=1;
  add(&b,0x12,0xf4,p.jobs[0].steps[0].prefix,4);add(&b,0x12,0xf4,positive,6);
  assert(!n57_job_read(&s,&p,0,values,&r) && b.sends==2);
  assert(!memcmp(b.requests[0],p.jobs[0].steps[0].request,4) && !memcmp(b.requests[1],req,3));
 }
 n57_session_close(&s);
 start(&s,&b);{
  /* A direct read becomes the same read through F303; clearing an undefined block is not an error. */
  static const unsigned char no_block[]={0x7f,0x2c,0x31},defined[]={0x6c,1,0xf3,3},data[]={0x62,0xf3,3,0x27,0x10};
  static const unsigned char define[]={0x2c,1,0xf3,3,0x45,0x17,1,2};
  N57Profile p;double values[N57_PROFILE_READS];memset(&p,0,sizeof p);p.job_count=1;p.count=1;
  memcpy(p.jobs[0].read.request,"\x22\x45\x17",3);p.jobs[0].read.size=3;
  memcpy(p.jobs[0].read.prefix,"\x62\x45\x17",3);p.jobs[0].read.prefix_size=3;
  memcpy(p.reads[0].prefix,"\x62\x45\x17",3);p.reads[0].prefix_size=3;
  p.reads[0].signal=N57_OIL;p.reads[0].offset=3;p.reads[0].width=5;p.reads[0].scale=.01;p.reads[0].add=-100;
  assert(n57_job_dynamic(&p,0)==-1 && n57_job_dynamic(&p,1)==-1); /* more than 4 bytes, no such job */
  p.reads[0].width=2;assert(!n57_job_dynamic(&p,0) && n57_job_dynamic(&p,0)==-1);
  add(&b,0x12,0xf4,no_block,3);add(&b,0x12,0xf4,defined,4);add(&b,0x12,0xf4,data,5);
  assert(!n57_job_read(&s,&p,0,values,&r) && b.sends==3 && values[0]>-.001 && values[0]<.001);
  assert(!memcmp(b.requests[0],"\x2c\x03\xf3\x03",4) && !memcmp(b.requests[1],define,8) && !memcmp(b.requests[2],"\x22\xf3\x03",3));
  { /* And back: the same bytes, asked directly. */
   static const unsigned char direct[]={0x62,0x45,0x17,0x27,0x10};N57Profile q=p;
   q.jobs[0].steps[1].request[6]=2;assert(n57_job_direct(&q,0)==-1); /* not from the start of the DID */
   q=p;q.jobs[0].steps[1].size=12;assert(n57_job_direct(&q,0)==-1 && n57_job_direct(&q,1)==-1); /* two DIDs, no such job */
   q=p;assert(!n57_job_direct(&q,0) && !q.jobs[0].step_count && n57_job_direct(&q,0)==-1);
   b.at=b.count=b.sends=0;add(&b,0x12,0xf4,direct,5);values[0]=9;
   assert(!n57_job_read(&s,&q,0,values,&r) && b.sends==1 && !memcmp(b.requests[0],"\x22\x45\x17",3) && values[0]>-.001 && values[0]<.001);
  }
  b.at=b.count=b.sends=0;add(&b,0x12,0xf4,p.jobs[0].steps[0].prefix,4);add(&b,0x12,0xf4,no_block,3);
  assert(n57_job_read(&s,&p,0,values,&r)==1 && r.nrc==0x31 && s.opened); /* the definition itself is refused */
 }
 n57_session_close(&s);
 {
  /* A missed reply keeps a session with sync; the late reply is dropped before the next query. */
  static const unsigned char rd[]={0x21,0xf0},rp[]={0x61,0xf0},late[]={0x61,0xf0,0x11,0x11},good[]={0x61,0xf0,0x22,0x22};
  static const unsigned char id[]={0x5a,0x80,1,2};
  for(i=0;i<2;i++){
   start(&s,&b);s.sync=1;if(i){b.count=1;b.results[0]=N57_RECEIVE_ERROR;}
   assert(n57_session_query(&s,rd,2,rp,2,&r)==2 && s.opened && s.stale && !b.closes);
   b.at=b.count=b.sends=0;add(&b,0x12,0xf4,late,4);add(&b,0x12,0xf4,id,4);add(&b,0x12,0xf4,id,4);add(&b,0x12,0xf4,good,4);
   assert(!n57_session_query(&s,rd,2,rp,2,&r) && b.sends==2 && !s.stale && r.bytes[2]==0x22);
   assert(!memcmp(b.requests[0],"\x1a\x80",2) && !memcmp(b.requests[1],rd,2));
   n57_session_close(&s);assert(!s.sync && !s.stale);
  }
  /* No identification: the job is not sent. A broken connection still closes. */
  start(&s,&b);s.sync=2;s.stale=1;assert(n57_session_query(&s,rd,2,rp,2,&r)==2 && b.sends==1 && s.opened && s.stale);
  assert(!memcmp(b.requests[0],"\x22\xf1\x50",3));
  b.at=0;b.count=1;b.results[0]=-1;assert(n57_session_query(&s,rd,2,rp,2,&r)==-1 && !s.opened && b.closes==1);
 }
{
  /* Whole sequences: block cleared, defined and read in one call; then only read. */
  static const unsigned char block[]={0x62,0xf3,0x03,1,2},refused[]={0x7f,0x2c,0x31};
  N57Profile p;N57Group g;double values[N57_PROFILE_READS];unsigned char valid[N57_PROFILE_READS];
  memset(&p,0,sizeof p);p.version=2;p.job_count=2;
  for(i=0;i<2;i++){N57Step *a=&p.jobs[i].read;a->size=3;a->request[0]=0x22;a->request[1]=(unsigned char)(0x40+i);a->prefix_size=3;a->prefix[0]=0x62;a->prefix[1]=a->request[1];}
  memset(&g,0,sizeof g);g.count=2;g.job[1]=1;g.size[0]=g.size[1]=1;
  memset(&b,0,sizeof b);n57_session_init(&s);assert(!n57_session_attach(&s,&whole,&b,0x12,0xf4));
  add(&b,0,0,block,5);
  assert(!n57_group_read(&s,&p,&g,values,valid,&r) && g.defined && b.sends==3 && b.target==0x12 && b.delay==2000);
  assert(!memcmp(b.requests[0],"\x2c\x03\xf3\x03",4) && !memcmp(b.requests[1],"\x2c\x01\xf3\x03\x40\x00\x01\x01\x41\x00\x01\x01",12));
  assert(!memcmp(b.requests[2],"\x22\xf3\x03",3));
  assert(!n57_group_read(&s,&p,&g,values,valid,&r) && b.sends==1 && !memcmp(b.requests[0],"\x22\xf3\x03",3));
  g.defined=0;b.count=0;add(&b,0,0,refused,3);
  assert(n57_group_read(&s,&p,&g,values,valid,&r)==1 && r.nrc==0x31 && !g.defined && s.opened);
  b.count=0;assert(query(&s,&r)==2 && s.opened && !b.closes);
  b.count=1;b.results[0]=N57_RECEIVE_ERROR;assert(query(&s,&r)==2 && s.opened);
  b.results[0]=-1;assert(query(&s,&r)==-1 && !s.opened && b.closes==1);
 }
#ifdef _WIN32
 /* Raw close must not consume another owner's Winsock startup reference. */
 {WSADATA ws;SOCKET sock;assert(!WSAStartup(MAKEWORD(2,2),&ws));
  start(&s,&b);n57_session_close(&s);sock=socket(AF_INET,SOCK_STREAM,0);
  assert(sock!=INVALID_SOCKET);closesocket(sock);WSACleanup();}
#endif
 puts("raw backend: UDS addressing, deadlines, NRC, validation, lifecycle and job preflight OK");return 0;
}
