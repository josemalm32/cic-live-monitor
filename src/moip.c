/* Raw transport over the CIC's MOIP service (127.0.0.1:10200), attached to
 * N57Session through N57TransportOps. Same protocol as CFW's diag transport:
 * register as diagnosis model 06/<tester>, FktID 0050 OpType 0 with payload
 * [tester, ecu, service...], replies OpType 0C [ecu, tester, response...].
 * Car 2026-12-20: tester F7/FA reaches the DDE (PT-CAN); F4 only K-CAN. */
#include "n57/diag.h"
#include <string.h>
#include <stdio.h>
#include <errno.h>
#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
typedef SOCKET Sock;
#define BADSOCK INVALID_SOCKET
#define CLOSESOCK closesocket
static uint32_t ms(void){return GetTickCount();}
static int nonblock(Sock s){u_long one=1;return ioctlsocket(s,FIONBIO,&one);}
static int pending_connect(void){int e=WSAGetLastError();return e==WSAEWOULDBLOCK||e==WSAEINPROGRESS;}
static int again(void){int e=WSAGetLastError();return e==WSAEWOULDBLOCK||e==WSAEINTR;}
#else
#include <unistd.h>
#include <time.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/time.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>
typedef int Sock;
#define BADSOCK (-1)
#define CLOSESOCK close
static uint32_t ms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint32_t)t.tv_sec*1000u+(uint32_t)t.tv_nsec/1000000u;}
static int nonblock(Sock s){int f=fcntl(s,F_GETFL,0);return f<0?-1:fcntl(s,F_SETFL,f|O_NONBLOCK);}
static int pending_connect(void){return errno==EINPROGRESS||errno==EAGAIN;}
static int again(void){return errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR;}
#endif

typedef struct { Sock s; unsigned tester; int open, network, snapshot; const char *why; unsigned char rx[2048]; } Moip;
static Moip g_moip = { BADSOCK, 0, 0, -1, 0, "", {0} };
unsigned n57_moip_port = 10200u;
unsigned char n57_moip_models[32];

static int wait_io(Sock s,int wr,uint32_t deadline)
{
 for(;;){
  fd_set f;struct timeval t;int r;int32_t left=(int32_t)(deadline-ms());
  if(left<=0)return 0;
  FD_ZERO(&f);FD_SET(s,&f);t.tv_sec=left/1000;t.tv_usec=(left%1000)*1000;
  r=select((int)s+1,wr?NULL:&f,wr?&f:NULL,NULL,&t);
  if(r>=0)return r>0;
  if(!again())return -1;
 }
}
static int xfer(Sock s,unsigned char *b,unsigned n,int wr,uint32_t deadline)
{
 while(n){
  int r=wait_io(s,wr,deadline);if(r<=0)return r;
  r=wr?send(s,(char*)b,(int)n,0):recv(s,(char*)b,(int)n,0);
  if(r==0)return -1;
  if(r<0){if(again())continue;return -1;}
  b+=r;n-=(unsigned)r;
 }
 return 1;
}
/* 1 frame (len), 0 timeout, -1 error (m->why). Updates network/registry state.
 * As in CFW's transport, registry notices never end the session: one without
 * instances can be the farewell of our own previous session. */
static int next_frame(Moip *m,uint32_t deadline,unsigned *len_out)
{
 unsigned len,i;int r=xfer(m->s,m->rx,4,0,deadline);
 if(r<=0){m->why=r?"connection closed by the service":"timeout";return r;}
 len=((unsigned)m->rx[0]<<8)|m->rx[1];
 *len_out=0;
 if(len<4u){m->why="malformed frame";return -1;}
 if(len>sizeof m->rx){                                          /* larger than any frame used here: read past it */
  uint32_t limit=ms()+2000u;
  for(len-=4u;len;len-=i){
   i=len>sizeof m->rx?(unsigned)sizeof m->rx:len;
   if(xfer(m->s,m->rx,i,0,limit)!=1){m->why="incomplete frame";return -1;}
  }
  return 1;
 }
 if(len>4u && xfer(m->s,m->rx+4,len-4u,0,ms()+1000u)!=1){m->why="incomplete frame";return -1;}
 *len_out=len;
 if(m->rx[2]==6 && len==8u && m->rx[4]!=0){m->why="protocol version";return -1;} /* server major must be 0 */
 if(m->rx[2]==3 && len==4u){
  if(m->rx[3]==4)m->network=1;else if(m->rx[3]==5||m->rx[3]==2)m->network=0;
 }
 if(m->rx[2]==2 && m->rx[3]==0xdb && len>=12u && !m->rx[4] && !m->rx[5] && m->rx[6]==2 &&
    m->rx[8]==10 && m->rx[9]<=1 && m->rx[10]==12 && !m->rx[11]){
  int change=m->rx[9]?4:(len>12u?m->rx[12]:-1);
  i=m->rx[9]?12u:13u;
  if(change<0 || change>4 || (len-i)%4u || (change<2 && i!=len))return 1; /* unusual notice: skip */
  if(change==4)memset(n57_moip_models,0,sizeof n57_moip_models);
  for(;i<len;i+=4u)if(m->rx[i+2]==6){
   unsigned inst=m->rx[i+3],bit=1u<<(inst&7u);
   if(change>=3)n57_moip_models[inst>>3]|=(unsigned char)bit;else n57_moip_models[inst>>3]&=(unsigned char)~bit;
  }
  if(change==4)m->snapshot=1;
 }
 return 1;
}
static void moip_close(void *ctx)
{
 Moip *m=(Moip*)ctx;
 if(m->s!=BADSOCK){
  CLOSESOCK(m->s);
#ifdef _WIN32
  WSACleanup();
#endif
 }
 m->s=BADSOCK;m->open=0;
}
static int moip_send(void *ctx,unsigned target,unsigned tester,const unsigned char *req,unsigned n,uint32_t deadline)
{
 Moip *m=(Moip*)ctx;unsigned char b[14+N57_REQUEST_BYTES];unsigned k=14u+n;
 if(!m->open || tester!=m->tester || !n || n>N57_REQUEST_BYTES || target>255u || target==tester)return -1;
 b[0]=(unsigned char)(k>>8);b[1]=(unsigned char)k;b[2]=2;b[3]=0xdb;b[4]=0;b[5]=0;
 b[6]=6;b[7]=(unsigned char)tester;b[8]=0;b[9]=0x50;b[10]=0;b[11]=0;
 b[12]=(unsigned char)tester;b[13]=(unsigned char)target;memcpy(b+14,req,n);
 if(n57_diag_trace)n57_diag_trace("tx",b,k);
 return xfer(m->s,b,k,1,deadline)==1?0:-1;
}
static int moip_receive(void *ctx,N57DiagFrame *f,uint32_t deadline)
{
 Moip *m=(Moip*)ctx;unsigned len;
 for(;;){
  int r=next_frame(m,deadline,&len);
  if(!r)return 0;
  if(r<0 || m->network==0){
   fprintf(stderr,"[moip] 06/%02X connection lost: %s\n",m->tester,r<0?m->why:"network off");return -1;
  }
  if(!len || m->rx[2]!=2 || m->rx[3]!=0xdb || len<12u || m->rx[6]!=6 || m->rx[7]!=m->tester || m->rx[8] || m->rx[9]!=0x50)continue;
  if(n57_diag_trace)n57_diag_trace("rx",m->rx,len);
  if(m->rx[10]==0x0f || m->rx[10]==0x09){                          /* MOST error: this request failed, not the link */
   unsigned at=m->rx[10]==0x0f?12u:14u;
   fprintf(stderr,"[moip] 06/%02X MOST error %02X %02X\n",m->tester,len>at?m->rx[at]:0u,len>at+1u?m->rx[at+1u]:0u);
   return N57_RECEIVE_ERROR;
  }
  if(m->rx[10]!=0x0c && m->rx[10]!=0x0d)continue;                   /* processing etc. */
  if(len<15u || len-14u>N57_DIAG_BYTES)return -1;
  f->source=m->rx[12];f->target=m->rx[13];f->size=len-14u;memcpy(f->bytes,m->rx+14,len-14u);
  return 1;
 }
}
static const N57TransportOps moip_ops={moip_send,moip_receive,moip_close};

int n57_session_open_moip(N57Session *s,unsigned target,unsigned tester)
{
 static const unsigned char hello[]={0,8,6,0xdb,0,1,0,2},ready[]={0,4,1,9};
 unsigned char model[]={0,8,1,0,5,6,0,0};
 Moip *m=&g_moip;struct sockaddr_in a;int e=0;unsigned len;uint32_t deadline=ms()+10000u,settle;
#ifdef _WIN32
 int el=sizeof e;WSADATA ws;if(WSAStartup(MAKEWORD(2,2),&ws))return -1;
#else
 socklen_t el=sizeof e;
#endif
 n57_session_close(s);moip_close(m);
 if(!target || target>255u || !tester || tester>254u || target==tester)goto fail_nosock;
 m->tester=tester;m->network=-1;m->snapshot=0;m->why="connect";
 m->s=socket(AF_INET,SOCK_STREAM,0);
 if(m->s==BADSOCK)goto fail_nosock;
#ifndef _WIN32
 if(m->s>=FD_SETSIZE)goto fail;
#endif
 if(nonblock(m->s))goto fail;
 memset(&a,0,sizeof a);a.sin_family=AF_INET;a.sin_port=htons((unsigned short)n57_moip_port);a.sin_addr.s_addr=htonl(0x7f000001UL);
 if(connect(m->s,(struct sockaddr*)&a,sizeof a) &&
    (!pending_connect() || wait_io(m->s,1,deadline)<=0 || getsockopt(m->s,SOL_SOCKET,SO_ERROR,(char*)&e,&el) || e))goto fail;
 if(xfer(m->s,(unsigned char*)hello,8,1,deadline)!=1 || xfer(m->s,(unsigned char*)ready,4,1,deadline)!=1)goto fail;
 /* Register only after a full registry and network status 04 (1.7 lesson). */
 while(!(m->snapshot && m->network==1)){
  int r=next_frame(m,deadline,&len);
  if(r<=0)goto fail;
 }
 model[6]=(unsigned char)tester;
 if(xfer(m->s,model,8,1,deadline)!=1)goto fail;
 settle=ms()+2000u;
 for(;;){int r=next_frame(m,settle,&len);if(r<0)goto fail;if(m->network==0){m->why="network off";goto fail;}if(!r)break;}
 m->open=1;
 if(n57_session_attach(s,&moip_ops,m,target,tester)){moip_close(m);return -1;}
 return 0;
fail:
 fprintf(stderr,"[moip] 06/%02X open failed: network=%d registry=%d reason=%s\n",tester,m->network,m->snapshot,m->why);
 moip_close(m);return -1;
fail_nosock:
#ifdef _WIN32
 WSACleanup();
#endif
 return -1;
}
