/* Diagnostic session over an attached transport (CFW). HSFZ and Tester Assistant over TCP are for the
 * bench tools and tests only: the app has no sockets. */
#include "n57/diag.h"
#include <string.h>
#include <stdio.h>
#ifdef N57_PRODUCTION
#include <cicfw/app.h>
#define clock_ms cfw_time_ms
#else
#include <errno.h>
#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
typedef SOCKET N57Socket;
#define BAD_SOCKET INVALID_SOCKET
#define close_socket closesocket
static uint32_t clock_ms(void){return GetTickCount();}
static int socket_error(void){return WSAGetLastError();}
static int retry_error(int e){return e==WSAEWOULDBLOCK || e==WSAEINTR;}
static int connecting(int e){return e==WSAEWOULDBLOCK || e==WSAEINPROGRESS;}
static int nonblocking(N57Socket s){u_long one=1;return ioctlsocket(s,FIONBIO,&one);}
#else
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>
typedef int N57Socket;
#define BAD_SOCKET (-1)
#define close_socket close
static uint32_t clock_ms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint32_t)t.tv_sec*1000u+(uint32_t)t.tv_nsec/1000000u;}
static int socket_error(void){return errno;}
static int retry_error(int e){return e==EAGAIN || e==EWOULDBLOCK || e==EINTR;}
static int connecting(int e){return e==EINPROGRESS || e==EWOULDBLOCK;}
static int nonblocking(N57Socket s){int f=fcntl(s,F_GETFL,0);return f<0?-1:fcntl(s,F_SETFL,f|O_NONBLOCK);}
#endif
#endif
#ifndef N57_PRODUCTION
static int wait_socket(N57Socket s,int writing,uint32_t deadline)
{
 for(;;){
  fd_set fds;struct timeval tv;int r;int32_t left=(int32_t)(deadline-clock_ms());
  if(left<=0)return 0;
  FD_ZERO(&fds);FD_SET(s,&fds);tv.tv_sec=left/1000;tv.tv_usec=(left%1000)*1000;
  r=select((int)s+1,writing?NULL:&fds,writing?&fds:NULL,NULL,&tv);
  if(r>=0)return r>0;
  if(!retry_error(socket_error()))return -1;
 }
}
#endif
void (*n57_diag_trace)(const char *what,const unsigned char *bytes,unsigned size);
#define TRACE(w,b,n) do{if(n57_diag_trace)n57_diag_trace((w),(b),(n));}while(0)
#ifndef N57_PRODUCTION
static void trace_error(const char *event,int error)
{
 char detail[64];snprintf(detail,sizeof detail,"%s error=%d",event,error);
 TRACE(detail,0,0);
}
static int transfer(N57Socket s,unsigned char *b,unsigned n,int writing,uint32_t deadline)
{
 unsigned pos=0;
 while(pos<n){
  int r=wait_socket(s,writing,deadline);
  if(r<=0){
   if(r<0)trace_error(writing?"wait write":"wait read",socket_error());
   else TRACE(writing?"write timeout":"read timeout",0,0);
   return 0;
  }
  r=writing?send(s,(const char*)b+pos,(int)(n-pos),0):recv(s,(char*)b+pos,(int)(n-pos),0);
  if(r>0)pos+=(unsigned)r;
  else if(!r){TRACE(writing?"send returned zero":"peer closed TCP connection",0,0);return 0;}
  else{
   int error=socket_error();
   if(!retry_error(error)){trace_error(writing?"send":"recv",error);return 0;}
  }
 }
 return 1;
}
#endif
void n57_session_init(N57Session *s)
{
 memset(s,0,sizeof *s);s->response_ms=2000;s->pending_ms=5000;s->total_ms=15000;
}
void n57_session_close(N57Session *s)
{
 if(s->opened){
  const N57TransportOps *ops=s->ops;void *ctx=s->context;
  s->opened=0;s->ops=NULL;s->context=NULL;s->assistant=0;s->sync=s->stale=0;
  if(ops){ops->close(ctx);return;}
#ifndef N57_PRODUCTION
  close_socket((N57Socket)s->socket);
#ifdef _WIN32
  WSACleanup();
#endif
#endif
 }
}
int n57_session_attach(N57Session *s,const N57TransportOps *ops,void *context,unsigned target,unsigned tester)
{
 if(!s || !ops || ((!ops->send || !ops->receive) && !ops->query) || !ops->close ||
    !target || target>255 || !tester || tester>255 || target==tester)return -1;
 n57_session_close(s);s->ops=ops;s->context=context;
 s->target=target;s->tester=tester;s->assistant=0;s->opened=1;return 0;
}
#ifndef N57_PRODUCTION
static int local_tcp_open(N57Session *s,unsigned port)
{
 N57Socket sock;struct sockaddr_in a;int err=0;
#ifdef _WIN32
 WSADATA ws;int optlen=sizeof err;
#else
 socklen_t optlen=sizeof err;
#endif
 n57_session_close(s);

#ifdef _WIN32
 if(WSAStartup(MAKEWORD(2,2),&ws))return -1;
#endif
 sock=socket(AF_INET,SOCK_STREAM,0);
 if(sock==BAD_SOCKET){
  trace_error("socket",socket_error());
#ifdef _WIN32
 WSACleanup();
#endif
  return -1;
 }
 s->socket=(uintptr_t)sock;s->opened=1;
#ifndef _WIN32
 if(sock>=FD_SETSIZE){TRACE("socket outside select range",0,0);goto fail;}
#endif
 if(nonblocking(sock)){trace_error("set nonblocking",socket_error());goto fail;}
 memset(&a,0,sizeof a);a.sin_family=AF_INET;a.sin_port=htons((unsigned short)port);
 a.sin_addr.s_addr=htonl(0x7f000001UL);
 if(connect(sock,(struct sockaddr*)&a,sizeof a)!=0){
  err=socket_error();
  if(!connecting(err)){trace_error("connect",err);goto fail;}
  err=wait_socket(sock,1,clock_ms()+s->response_ms);
  if(err<0){trace_error("wait connect",socket_error());goto fail;}
  if(!err){TRACE("connect timeout",0,0);goto fail;}
  if(getsockopt(sock,SOL_SOCKET,SO_ERROR,(char*)&err,&optlen)!=0){trace_error("get SO_ERROR",socket_error());goto fail;}
  if(err){trace_error("connect SO_ERROR",err);goto fail;}
 }
 TRACE("connected",0,0);
 return 0;
fail:n57_session_close(s);return -1;
}
int n57_session_open(N57Session *s,unsigned port,unsigned target,unsigned tester)
{
 if(!port || port>65535 || !target || target>255 || !tester || tester>255 || target==tester){
  n57_session_close(s);TRACE("invalid HSFZ connection parameters",0,0);return -1;
 }
 if(local_tcp_open(s,port))return -1;
 s->target=target;s->tester=tester;s->assistant=0;
 return 0;
}
int n57_moip_check(void)
{
 N57Session probe;N57Socket sock;int r,result;char greeting[1024];
 n57_session_init(&probe);
 probe.response_ms=750;
 /* Second's default service configuration. No fallback to HSFZ or other endpoints. */
 if(local_tcp_open(&probe,0x27d8))return N57_MOIP_FAILED;
 sock=(N57Socket)probe.socket;
 r=wait_socket(sock,0,clock_ms()+400u);
 if(r==0)result=N57_MOIP_QUIET;
 else if(r<0){trace_error("MOIP wait",socket_error());result=N57_MOIP_READ_ERROR;}
 else{
  r=recv(sock,greeting,sizeof greeting,0);
  if(r<0){trace_error("MOIP read",socket_error());result=N57_MOIP_READ_ERROR;}
  else result=r?N57_MOIP_DATA:N57_MOIP_EOF;
 }
 n57_session_close(&probe);
 return result;
}
int n57_session_open_tas(N57Session *s,unsigned port,unsigned target,unsigned tester)
{
 if(!target || target>255 || target==N57_TAS_ADDRESS || target==tester){
  TRACE("invalid TAS target",0,0);
  n57_session_close(s);return -1;
 }
 if(n57_session_open(s,port,N57_TAS_ADDRESS,tester))return -1;
 s->target=target;s->assistant=N57_TAS_ADDRESS;return 0;
}
#endif
/* Common raw UDS acceptance for HSFZ and attached transports.
 * 3 means another ECU/tester, 5 means response pending; other results public. */
static int accept_uds(N57Session *s,unsigned source,unsigned target,const unsigned char *bytes,unsigned n,
                      const unsigned char *req,const unsigned char *prefix,unsigned pn,N57Response *out)
{
 if(n>N57_DIAG_BYTES || !n)return -1;
 if(source!=s->target || target!=s->tester)return 3;
 if(n==3 && bytes[0]==0x7f && bytes[1]==req[0]){
  if(bytes[2]==0x78)return 5;
  out->nrc=bytes[2];return 1;
 }
 out->size=n;memcpy(out->bytes,bytes,n); /* kept on a mismatch too: the log shows it */
 return n<pn || memcmp(bytes,prefix,pn) || (req[0]==0x22 && n==pn)?-1:0;
}
#ifndef N57_PRODUCTION
/* TAS UDS result: 71 01 0F 0B ECU length_BE16 payload. Outer pending/NRC
 * belongs to service31 at the assistant, not to the ECU's inner service. */
static int accept_tas(N57Session *s,unsigned source,unsigned target,const unsigned char *b,unsigned n,
                      const unsigned char *req,const unsigned char *prefix,unsigned pn,N57Response *out)
{
 unsigned size;
 if(source!=s->assistant || target!=s->tester)return 3;
 if(n==3 && b[0]==0x7f && b[1]==0x31){
  if(b[2]==0x78)return 5;
  out->gateway_nrc=b[2];return 4;
 }
 if(n<8 || memcmp(b,"\x71\x01\x0f\x0b",4))return -1;
 size=((unsigned)b[5]<<8)|b[6];
 if(size>N57_DIAG_BYTES || size!=n-7u)return -1;
 return accept_uds(s,b[4],s->tester,b+7,size,req,prefix,pn,out);
}
#endif
static int sync_reply(const N57Session *s,const N57DiagFrame *f)
{
 return s->sync && f->source==s->target && f->target==s->tester &&
  (s->sync==1?f->size>2 && !memcmp(f->bytes,"\x5a\x80",2):f->size>3 && !memcmp(f->bytes,"\x62\xf1\x50",3));
}
/* The ECU answers in order: once it identifies itself, no reply to an earlier request is
 * left. Without this a late 6C F0 or data reply would be taken for the next job's.
 * 0 done, 2 no answer yet, -1 connection lost. */
static int resync(N57Session *s)
{
 static const unsigned char ask[2][3]={{0x1a,0x80,0},{0x22,0xf1,0x50}};
 unsigned i;uint32_t deadline=clock_ms()+s->response_ms;
 if(s->ops->send(s->context,s->target,s->tester,ask[s->sync-1u],s->sync==1?2u:3u,deadline))return -1;
 for(i=0;i<256;i++){
  N57DiagFrame frame;int received;
  memset(&frame,0,sizeof frame);received=s->ops->receive(s->context,&frame,deadline);
  if(received==0 || received==N57_RECEIVE_ERROR)return 2;
  if(received!=1)return -1;
  if(sync_reply(s,&frame)){s->stale=0;return 0;}
 }
 return -1;
}
static int query_raw(N57Session *s,const unsigned char *req,unsigned size,
                     const unsigned char *prefix,unsigned pn,N57Response *out)
{
 unsigned i;uint32_t total,deadline;
 int result=-1;
 if(s->stale){
  result=resync(s);
  if(result==2)return result;
  if(result)goto done;
  result=-1;
 }
 total=clock_ms()+s->total_ms;deadline=clock_ms()+s->response_ms;
 if((int32_t)(deadline-total)>0)deadline=total;
 if((int32_t)(deadline-clock_ms())<=0){result=2;goto done;}
 if(s->ops->send(s->context,s->target,s->tester,req,size,deadline))goto done;
 for(i=0;i<256;i++){
  N57DiagFrame frame;int received;
  if((int32_t)(deadline-total)>0)deadline=total;
  if((int32_t)(deadline-clock_ms())<=0){result=2;goto done;}
  memset(&frame,0,sizeof frame);received=s->ops->receive(s->context,&frame,deadline);
  if(received!=1){result=received==0 || received==N57_RECEIVE_ERROR?2:-1;goto done;}
  if(sync_reply(s,&frame) && !(req[0]==0x1a || (req[0]==0x22 && !memcmp(req,"\x22\xf1\x50",3))))continue; /* late answer to resync() */
  if((int32_t)(deadline-clock_ms())<=0){result=2;goto done;}
  result=accept_uds(s,frame.source,frame.target,frame.bytes,frame.size,req,prefix,pn,out);
  if(result==3){result=2;continue;}
  if(result==5){deadline=clock_ms()+s->pending_ms;result=2;continue;}
  if(result==0 || result==1)return result;
  goto done;
 }
 result=-1;
done:
 if(result==2 && s->sync){s->stale=1;return result;} /* a missed reply is not a lost connection */
 n57_session_close(s);return result;
}
/* A transport that takes whole sequences. A missed reply leaves the session open. */
static int query_whole(N57Session *s,const N57Step *steps,unsigned count,N57Response *out)
{
 const N57Step *last=&steps[count-1u];N57DiagFrame f;unsigned i;int rc;
 memset(out,0,sizeof *out);
 for(i=0;i<count;i++)if(!n57_request_allowed(steps[i].request,steps[i].size,steps[i].prefix,steps[i].prefix_size)){
  TRACE("request blocked by read-only guard",0,0);return -1;
 }
 rc=s->ops->query(s->context,s->target,steps,count,s->response_ms,&f);
 if(rc==0 || rc==N57_RECEIVE_ERROR)return 2;
 if(rc==1 && f.size==3 && f.bytes[0]==0x7f){out->nrc=f.bytes[2];return 1;} /* of any of the steps */
 if(rc==1)rc=accept_uds(s,s->target,s->tester,f.bytes,f.size,last->request,last->prefix,last->prefix_size,out);
 if(rc)n57_session_close(s);
 return rc;
}
#ifndef N57_PRODUCTION
static int tcp_query(N57Session *s,const unsigned char *req,unsigned size,
                     const unsigned char *prefix,unsigned pn,N57Response *out)
{
 unsigned char tx[N57_REQUEST_BYTES+15],head[6],body[N57_DIAG_BYTES+9];
 unsigned i,n,type,wire_size=size;int result=2;uint32_t deadline,total;N57Socket sock;
 sock=(N57Socket)s->socket;total=clock_ms()+s->total_ms;deadline=clock_ms()+s->response_ms;
 memset(tx,0,8);tx[5]=1;
 tx[6]=(unsigned char)s->tester;tx[7]=(unsigned char)(s->assistant?s->assistant:s->target);
 if(s->assistant){
  memcpy(tx+8,"\x31\x01\x0f\x0b",4);tx[12]=(unsigned char)s->target;
  tx[13]=(unsigned char)(size>>8);tx[14]=(unsigned char)size;
  memcpy(tx+15,req,size);wire_size+=7;
 }else memcpy(tx+8,req,size);
 tx[2]=(unsigned char)((wire_size+2u)>>8);tx[3]=(unsigned char)(wire_size+2u);
 if((int32_t)(deadline-total)>0)deadline=total;
 if(!transfer(sock,tx,wire_size+8u,1,deadline)){TRACE("request not fully sent",tx,wire_size+8u);goto done;}
 TRACE("tx",tx,wire_size+8u);
 for(i=0;i<256;i++){
  if((int32_t)(deadline-total)>0)deadline=total;
  if(!transfer(sock,head,6,0,deadline)){TRACE(out->ack?"no response after ack":"no ack/response",0,0);goto done;}
  if(head[0] || head[1]){TRACE("invalid HSFZ header",head,6);result=-1;goto done;}
  n=((unsigned)head[2]<<8)|head[3];type=((unsigned)head[4]<<8)|head[5];
  if(n>(s->assistant?sizeof body:N57_DIAG_BYTES)){TRACE("HSFZ payload too large",head,6);result=-1;goto done;}
  if(n && !transfer(sock,body,n,0,deadline)){TRACE("short body",head,6);goto done;}
  {unsigned char t[6+N57_DIAG_BYTES+9];memcpy(t,head,6);if(n)memcpy(t+6,body,n);TRACE("rx",t,n+6u);}
  if(type==0x12){
   unsigned char alive[]={0,0,0,2,0,0x13,0,0};alive[7]=(unsigned char)s->tester;
   if(!transfer(sock,alive,sizeof alive,1,deadline))goto done;
   continue;
  }
  if(type==0xff){TRACE("HSFZ NACK",body,n);result=4;goto done;}
  if(type==2){
   if(!n || n>wire_size+2u || memcmp(body,tx+6,n)){TRACE("HSFZ ACK does not match request",body,n);result=-1;goto done;}
   TRACE("HSFZ ACK",0,0);out->ack=1;continue;
  }
  if(type!=1)continue;
  if(n<3){TRACE("HSFZ data frame too short",body,n);result=-1;goto done;}
  result=s->assistant?accept_tas(s,body[0],body[1],body+2,n-2u,req,prefix,pn,out):
                      accept_uds(s,body[0],body[1],body+2,n-2u,req,prefix,pn,out);
  if(result==3){TRACE("ignored response from different address",0,0);result=2;continue;}
  if(result==5){
   TRACE(s->assistant && n==5?"TAS response pending":"DDE response pending",0,0);
   deadline=clock_ms()+s->pending_ms;result=2;continue;
  }
  if(!result){TRACE("DDE positive response",0,0);return result;}
  if(result==1){unsigned char nrc=(unsigned char)out->nrc;TRACE("DDE negative response NRC", &nrc,1);return result;}
  if(result==4){unsigned char nrc=(unsigned char)out->gateway_nrc;TRACE("TAS negative response NRC",&nrc,1);}
  else TRACE("invalid TAS/DDE response",0,0);
  goto done;
 }
 result=-1;
done:n57_session_close(s);return result;
}
#endif
int n57_session_query(N57Session *s,const unsigned char *req,unsigned size,
                      const unsigned char *prefix,unsigned pn,N57Response *out)
{
 memset(out,0,sizeof *out);
 if(!s->opened){TRACE("request blocked: session closed",0,0);return -1;}
 if(!n57_request_allowed(req,size,prefix,pn)){TRACE("request blocked by read-only guard",0,0);return -1;}
 if(s->ops && s->ops->query){
  N57Step one;
  if(pn>sizeof one.prefix)return -1;
  memcpy(one.request,req,size);one.size=size;memcpy(one.prefix,prefix,pn);one.prefix_size=pn;
  return query_whole(s,&one,1,out);
 }
 if(s->ops)return query_raw(s,req,size,prefix,pn,out);
#ifdef N57_PRODUCTION
 return -1;
#else
 return tcp_query(s,req,size,prefix,pn,out);
#endif
}
#ifndef N57_PRODUCTION
int n57_query(unsigned port,unsigned target,unsigned tester,const unsigned char *req,
              unsigned size,const unsigned char *prefix,unsigned pn,N57Response *out)
{
 N57Session s;int rc;n57_session_init(&s);memset(out,0,sizeof *out);
 if(!n57_request_allowed(req,size,prefix,pn))return -1;
 rc=n57_session_open(&s,port,target,tester);
 if(!rc)rc=n57_session_query(&s,req,size,prefix,pn,out);
 n57_session_close(&s);return rc;
}
#endif
/* Reply size used by a direct read (22 <did>) of 1..4 data bytes, 0 for any other job. */
static unsigned direct_size(const N57Profile *p,unsigned job)
{
 const N57Job *j=&p->jobs[job];unsigned i,n=0;
 if(j->step_count || j->read.size!=3 || j->read.request[0]!=0x22 || j->read.request[1]==0xf3)return 0;
 for(i=0;i<p->count;i++)if(p->reads[i].job==job){
  unsigned end=p->reads[i].offset+p->reads[i].width;
  if(end>n)n=end;
 }
 return n<4 || n>7?0:n;
}
int n57_job_dynamic(N57Profile *p,unsigned job)
{
 N57Job *j;unsigned i,n;
 if(job>=p->job_count)return -1;
 j=&p->jobs[job];n=direct_size(p,job);
 if(!n)return -1; /* 62 <did> and 1..4 data bytes: the reply keeps the same offsets */
 memset(j->steps,0,sizeof j->steps);
 memcpy(j->steps[0].request,"\x2c\x03\xf3\x03",4);j->steps[0].size=4;
 memcpy(j->steps[0].prefix,"\x6c\x03\xf3\x03",4);j->steps[0].prefix_size=4;
 memcpy(j->steps[1].request,"\x2c\x01\xf3\x03",4);
 memcpy(j->steps[1].request+4,j->read.request+1,2);
 j->steps[1].request[6]=1;j->steps[1].request[7]=(unsigned char)(n-3u);j->steps[1].size=8;
 memcpy(j->steps[1].prefix,"\x6c\x01\xf3\x03",4);j->steps[1].prefix_size=4;
 j->step_count=2;
 memcpy(j->read.request+1,"\xf3\x03",2);memcpy(j->read.prefix+1,"\xf3\x03",2);
 for(i=0;i<p->count;i++)if(p->reads[i].job==job)memcpy(p->reads[i].prefix+1,"\xf3\x03",2); /* checked when decoding */
 return 0;
}
int n57_job_direct(N57Profile *p,unsigned job)
{
 N57Job *j;const N57Step *d;unsigned i;unsigned char did[2];
 if(job>=p->job_count)return -1;
 j=&p->jobs[job];d=&j->steps[1];
 /* One value from the start of one DID: 62 <did> carries it at the same offset as 62 F3 03. */
 if(j->step_count!=2 || j->read.size!=3 || memcmp(j->read.request,"\x22\xf3\x03",3) || d->size!=8 ||
    memcmp(d->request,"\x2c\x01\xf3\x03",4) || d->request[6]!=1)return -1;
 memcpy(did,d->request+4,2);
 memcpy(j->read.request+1,did,2);memcpy(j->read.prefix+1,did,2);
 for(i=0;i<p->count;i++)if(p->reads[i].job==job)memcpy(p->reads[i].prefix+1,did,2);
 memset(j->steps,0,sizeof j->steps);j->step_count=0;
 return 0;
}
enum {ALONE,BLOCK_F0,BLOCK_F303,IDS_10};
/* How a job can share a request, and the data bytes it takes there. */
static unsigned group_kind(const N57Profile *p,unsigned job,unsigned length,unsigned *size)
{
 const N57Job *j=&p->jobs[job];unsigned i;
 *size=length;
 if(!length)return ALONE;
 if(j->read.request[0]==0x2c)return IDS_10;
 if(j->step_count==2 && j->read.request[0]==0x21)return j->steps[1].request[4]==length?BLOCK_F0:ALONE;
 if(j->step_count==2){
  unsigned n=0;
  for(i=7;i<j->steps[1].size;i+=4)n+=j->steps[1].request[i];
  return n==length?BLOCK_F303:ALONE;
 }
 /* Direct reads share F303 on UDS only: the short reads of the KWP profiles have no F303. */
 i=p->version==3?0u:direct_size(p,job);
 *size=i?i-3u:0u;
 return i?BLOCK_F303:ALONE;
}
unsigned n57_group_plan(const N57Profile *p,unsigned job,const unsigned *interval,
                        const unsigned char *length,unsigned limit,N57Group *g)
{
 unsigned order[N57_PROFILE_READS],size[N57_PROFILE_READS],i,k,n=0,at=0,kind;N57Group r;
 if(limit>N57_GROUP_JOBS)limit=N57_GROUP_JOBS;
 if(job>=p->job_count || limit<2)return 0;
 kind=group_kind(p,job,length[job],&i);
 if(kind==ALONE)return 0;
 for(i=0;i<p->job_count;i++){
  if(interval[i]==0xffffffffu || group_kind(p,i,length[i],&size[i])!=kind)continue;
  for(k=n++;k && interval[order[k-1]]>interval[i];k--)order[k]=order[k-1];
  order[k]=i;
 }
 while(at<n && order[at]!=job)at++;
 if(at==n)return 0;
 memset(&r,0,sizeof r);
 for(i=at-at%limit;i<n && r.count<limit;i++){r.job[r.count]=(unsigned char)order[i];r.size[r.count++]=(unsigned char)size[order[i]];}
 if(r.count<2)return r.count;
 if(g->count!=r.count || memcmp(g->job,r.job,sizeof r.job) || memcmp(g->size,r.size,sizeof r.size))*g=r;
 return g->count;
}
static void set_step(N57Step *a,const char *req,unsigned size,const char *prefix,unsigned pn)
{
 memcpy(a->request,req,size);a->size=size;memcpy(a->prefix,prefix,pn);a->prefix_size=pn;
}
/* Run steps in order; out is the reply to the last one, or to the one that failed. */
static int sequence(N57Session *s,const N57Step *steps,unsigned count,N57Response *out)
{
 unsigned i;int rc=-1;
 if(s->opened && s->ops && s->ops->query)return query_whole(s,steps,count,out);
 for(i=0;i<count;i++){
  const N57Step *a=&steps[i];
  rc=n57_session_query(s,a->request,a->size,a->prefix,a->prefix_size,out);
  /* Clearing a block that is not defined yet may be answered with NRC 31: nothing to clear. */
  if(rc==1 && i+1u<count && out->nrc==0x31 && a->request[0]==0x2c &&
     ((a->size==4 && a->request[1]==3) || (a->size==3 && a->request[2]==4)))continue;
  if(rc)return rc;
 }
 return rc;
}
/* The request that defines the block of a group. */
static int group_define(const N57Profile *p,const N57Group *g,int kwp,N57Step *out)
{
 unsigned char *q=out->request;unsigned i,k,n,at=1;
 set_step(out,kwp?"\x2c\xf0":"\x2c\x01\xf3\x03",kwp?2u:4u,kwp?"\x6c\xf0":"\x6c\x01\xf3\x03",kwp?2u:4u);n=out->size;
 for(i=0;i<g->count;i++){
  const N57Job *j=&p->jobs[g->job[i]];const N57Step *a=&j->steps[1];
  if(kwp){
   if(n+6u>N57_REQUEST_BYTES)return -1;
   memcpy(q+n,a->request+2,6);q[n+1]=(unsigned char)at;n+=6;at+=g->size[i];
  }else if(j->step_count){
   k=a->size-4u;if(n+k>N57_REQUEST_BYTES)return -1;
   memcpy(q+n,a->request+4,k);n+=k;
  }else{
   if(n+4u>N57_REQUEST_BYTES)return -1;
   memcpy(q+n,j->read.request+1,2);q[n+2]=1;q[n+3]=g->size[i];n+=4;
  }
 }
 out->size=n;return 0;
}
int n57_group_read(N57Session *s,const N57Profile *p,N57Group *g,double values[N57_PROFILE_READS],
                   unsigned char valid[N57_PROFILE_READS],N57Response *r)
{
 unsigned char q[N57_REQUEST_BYTES],one[3+255];unsigned i,k,n,pn,at,total=0,kind;int rc;
 memset(valid,0,N57_PROFILE_READS);
 if(g->count<2 || g->count>N57_GROUP_JOBS)return -1;
 {const N57Job *j=&p->jobs[g->job[0]];kind=j->read.request[0]==0x2c?IDS_10:j->read.request[0]==0x21?BLOCK_F0:BLOCK_F303;}
 for(i=0;i<g->count;i++)total+=g->size[i];
 if(kind==IDS_10){
  memcpy(q,"\x2c\x10",2);n=2;pn=2;
  for(i=0;i<g->count;i++){
   const N57Step *a=&p->jobs[g->job[i]].read;k=a->size-2u;
   if(n+k>sizeof q)return -1;
   memcpy(q+n,a->request+2,k);n+=k;
  }
  rc=n57_session_query(s,q,n,(const unsigned char*)"\x6c\x10",2,r);
 }else{
  N57Step steps[3];int kwp=kind==BLOCK_F0;
  set_step(&steps[0],kwp?"\x2c\xf0\x04":"\x2c\x03\xf3\x03",kwp?3u:4u,kwp?"\x6c\xf0":"\x6c\x03\xf3\x03",kwp?2u:4u);
  if(group_define(p,g,kwp,&steps[1]))return -1;
  pn=kwp?2u:3u;
  set_step(&steps[2],kwp?"\x21\xf0":"\x22\xf3\x03",pn,kwp?"\x61\xf0":"\x62\xf3\x03",pn);
  rc=g->defined?sequence(s,&steps[2],1,r):sequence(s,steps,3,r);
  if(!rc)g->defined=1;
 }
 if(rc)return rc;
 if(r->size!=pn+total)return -1; /* the values cannot be told apart */
 for(i=0,at=pn;i<g->count;at+=g->size[i++]){
  /* Same bytes as the job's own reply. */
  const N57Step *a=&p->jobs[g->job[i]].read;
  memcpy(one,a->prefix,a->prefix_size);memcpy(one+a->prefix_size,r->bytes+at,g->size[i]);
  for(k=0;k<p->count;k++)if(p->reads[k].job==g->job[i])
   valid[k]=(unsigned char)!n57_decode(&p->reads[k],one,a->prefix_size+g->size[i],&values[k]);
 }
 return 0;
}
int n57_job_read(N57Session *s,const N57Profile *p,unsigned job,
                 double values[N57_PROFILE_READS],N57Response *r)
{
 const N57Job *j;unsigned i;int rc;double temp[N57_PROFILE_READS];N57Step steps[N57_JOB_STEPS+1];
 if(job>=p->job_count)return -1;
 j=&p->jobs[job];
 /* Do not mutate a dynamic DID until the whole job has passed validation. */
 if(j->step_count>N57_JOB_STEPS ||
    !n57_request_allowed(j->read.request,j->read.size,j->read.prefix,j->read.prefix_size))return -1;
 for(i=0;i<j->step_count;i++){
  const N57Step *a=&j->steps[i];
  if(!n57_request_allowed(a->request,a->size,a->prefix,a->prefix_size))return -1;
  steps[i]=*a;
  if(a->request[1]==0xf0)steps[i].prefix_size=2; /* KWP: only 6C <local id> is certain; no real answer was available */
 }
 steps[i]=j->read;
 rc=sequence(s,steps,i+1u,r);
 if(rc)return rc;
 for(i=0;i<p->count;i++)if(p->reads[i].job==job && n57_decode(&p->reads[i],r->bytes,r->size,&temp[i])){
  TRACE("DDE payload could not be decoded",0,0);return -1;
 }
 for(i=0;i<p->count;i++)if(p->reads[i].job==job)values[i]=temp[i];
 return 0;
}
