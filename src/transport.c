/* Diagnostic session over HSFZ, Tester Assistant, or attached raw UDS. */
#include "n57/diag.h"
#include <string.h>
#include <errno.h>
#include <stdio.h>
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
void (*n57_diag_trace)(const char *what,const unsigned char *bytes,unsigned size);
#define TRACE(w,b,n) do{if(n57_diag_trace)n57_diag_trace((w),(b),(n));}while(0)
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
void n57_session_init(N57Session *s)
{
 memset(s,0,sizeof *s);s->response_ms=2000;s->pending_ms=5000;s->total_ms=15000;
}
void n57_session_close(N57Session *s)
{
 if(s->opened){
  const N57TransportOps *ops=s->ops;void *ctx=s->context;
  s->opened=0;s->ops=NULL;s->context=NULL;s->assistant=0;
  if(ops){ops->close(ctx);return;}
  close_socket((N57Socket)s->socket);
#ifdef _WIN32
 WSACleanup();
#endif
 }
}
int n57_session_attach(N57Session *s,const N57TransportOps *ops,void *context,unsigned target,unsigned tester)
{
 if(!s || !ops || !ops->send || !ops->receive || !ops->close ||
    !target || target>255 || !tester || tester>255 || target==tester)return -1;
 n57_session_close(s);s->ops=ops;s->context=context;
 s->target=target;s->tester=tester;s->assistant=0;s->opened=1;return 0;
}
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
static int query_raw(N57Session *s,const unsigned char *req,unsigned size,
                     const unsigned char *prefix,unsigned pn,N57Response *out)
{
 unsigned i;uint32_t total=clock_ms()+s->total_ms,deadline=clock_ms()+s->response_ms;
 int result=-1;
 if((int32_t)(deadline-total)>0)deadline=total;
 if((int32_t)(deadline-clock_ms())<=0){result=2;goto done;}
 if(s->ops->send(s->context,s->target,s->tester,req,size,deadline))goto done;
 for(i=0;i<256;i++){
  N57DiagFrame frame;int received;
  if((int32_t)(deadline-total)>0)deadline=total;
  if((int32_t)(deadline-clock_ms())<=0){result=2;goto done;}
  memset(&frame,0,sizeof frame);received=s->ops->receive(s->context,&frame,deadline);
  if(received!=1){result=received==0?2:-1;goto done;}
  if((int32_t)(deadline-clock_ms())<=0){result=2;goto done;}
  result=accept_uds(s,frame.source,frame.target,frame.bytes,frame.size,req,prefix,pn,out);
  if(result==3){result=2;continue;}
  if(result==5){deadline=clock_ms()+s->pending_ms;result=2;continue;}
  if(result==0 || result==1)return result;
  goto done;
 }
 result=-1;
done:n57_session_close(s);return result;
}
int n57_session_query(N57Session *s,const unsigned char *req,unsigned size,
                      const unsigned char *prefix,unsigned pn,N57Response *out)
{
 unsigned char tx[N57_REQUEST_BYTES+15],head[6],body[N57_DIAG_BYTES+9];
 unsigned i,n,type,wire_size=size;int result=2;uint32_t deadline,total;N57Socket sock;
 memset(out,0,sizeof *out);
 if(!s->opened){TRACE("request blocked: session closed",0,0);return -1;}
 if(!n57_request_allowed(req,size,prefix,pn)){TRACE("request blocked by read-only guard",0,0);return -1;}
 if(s->ops)return query_raw(s,req,size,prefix,pn,out);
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
int n57_query(unsigned port,unsigned target,unsigned tester,const unsigned char *req,
              unsigned size,const unsigned char *prefix,unsigned pn,N57Response *out)
{
 N57Session s;int rc;n57_session_init(&s);memset(out,0,sizeof *out);
 if(!n57_request_allowed(req,size,prefix,pn))return -1;
 rc=n57_session_open(&s,port,target,tester);
 if(!rc)rc=n57_session_query(&s,req,size,prefix,pn,out);
 n57_session_close(&s);return rc;
}
int n57_job_dynamic(N57Profile *p,unsigned job)
{
 N57Job *j;unsigned i,n=0;
 if(job>=p->job_count)return -1;
 j=&p->jobs[job];
 if(j->step_count || j->read.size!=3 || j->read.request[0]!=0x22 || j->read.request[1]==0xf3)return -1;
 for(i=0;i<p->count;i++)if(p->reads[i].job==job){
  unsigned end=p->reads[i].offset+p->reads[i].width;
  if(end>n)n=end;
 }
 if(n<4 || n>7)return -1; /* 62 <did> and 1..4 data bytes: the reply keeps the same offsets */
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
int n57_job_read(N57Session *s,const N57Profile *p,unsigned job,
                 double values[N57_PROFILE_READS],N57Response *r)
{
 const N57Job *j;unsigned i;int rc;double temp[N57_PROFILE_READS];
 if(job>=p->job_count)return -1;
 j=&p->jobs[job];
 /* Do not mutate a dynamic DID until the whole job has passed validation. */
 if(j->step_count>N57_JOB_STEPS ||
    !n57_request_allowed(j->read.request,j->read.size,j->read.prefix,j->read.prefix_size))return -1;
 for(i=0;i<j->step_count;i++){
  const N57Step *a=&j->steps[i];
  if(!n57_request_allowed(a->request,a->size,a->prefix,a->prefix_size))return -1;
 }
 for(i=0;i<j->step_count;i++){
  const N57Step *a=&j->steps[i];
  /* KWP: only 6C <local id> is certain; the profiles were made without a real answer. */
  rc=n57_session_query(s,a->request,a->size,a->prefix,a->request[1]==0xf0?2u:a->prefix_size,r);
  /* Clearing a block that is not defined yet may be answered with NRC 31: nothing to clear. */
  if(rc==1 && r->nrc==0x31 && ((a->size==4 && a->request[1]==3) || (a->size==3 && a->request[2]==4)))continue;
  if(rc)return rc;
 }
 rc=n57_session_query(s,j->read.request,j->read.size,j->read.prefix,j->read.prefix_size,r);
 if(rc)return rc;
 for(i=0;i<p->count;i++)if(p->reads[i].job==job && n57_decode(&p->reads[i],r->bytes,r->size,&temp[i])){
  TRACE("DDE payload could not be decoded",0,0);return -1;
 }
 for(i=0;i<p->count;i++)if(p->reads[i].job==job)values[i]=temp[i];
 return 0;
}
