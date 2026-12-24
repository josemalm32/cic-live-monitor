#include "n57/diag.h"
#include "n57/ipc.h"
#include "n57/storage.h"
#include "n57/control.h"
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "engine.h"
static volatile sig_atomic_t stopped;
/* CFW captures this process in the plugin log. Write each trace as one line. */
static void trace(const char *what,const unsigned char *b,unsigned n)
{
 char line[320];
 unsigned i;size_t used=(size_t)snprintf(line,sizeof line,"[collector %lu] %.48s",(unsigned long)n57_now(),what);
 for(i=0;i<n && i<64;i++)used+=(size_t)snprintf(line+used,sizeof line-used," %02X",b[i]);
 used+=(size_t)snprintf(line+used,sizeof line-used,"%s\n",n>64?" ...":"");
 write(STDERR_FILENO,line,used);
}
static void stop(int s){(void)s;stopped=1;}
static void diag_result(const char *operation,int rc,const N57Response *r)
{
 fprintf(stderr,"[collector %lu] %s rc=%d ack=%u dde_nrc=%02X tas_nrc=%02X bytes=%u\n",
         (unsigned long)n57_now(),operation,rc,r->ack,r->nrc,r->gateway_nrc,r->size);
 if(rc<0 && r->size && r->size<=16u){ /* answered, but the value was not accepted: keep it */
  char raw[36];unsigned i;
  for(i=0;i<r->size;i++)sprintf(raw+i*2,"%02X",r->bytes[i]);
  fprintf(stderr,"[collector %lu] %s rejected value, reply=%s\n",(unsigned long)n57_now(),operation,raw);
 }
}
/* The last failure of each job, for the CSV log. Kept after a success: the log may be turned on later. */
typedef struct {char result[12],request[24];} ReadFault;
static void note_fault(ReadFault *f,N57Log *log,const N57Job *j,int rc,const N57Response *r)
{
 ReadFault now;const N57Step *a=j->step_count==2?&j->steps[1]:&j->read;unsigned i;
 if(rc==1)snprintf(now.result,sizeof now.result,"NRC %02X",r->nrc&255u);
 else strcpy(now.result,rc==2?"no reply":rc<0 && r->size?"bad reply":"failed");
 for(i=0;i<a->size && i<(sizeof now.request-1u)/2u;i++)sprintf(now.request+i*2,"%02X",a->request[i]);
 now.request[i*2]=0;
 if(!strcmp(f->result,now.result) && !strcmp(f->request,now.request))return;
 *f=now;
 if(log->file)n57_log_error(log,n57_now(),f->result,f->request);
}
/* Log which ECU answered: the diagnosis index only (KWP: with the variant), not the whole reply. */
static void log_identity(const N57Response *r,const char *profile)
{
 unsigned from=r->bytes[0]==0x5a?10u:3u,to=r->bytes[0]==0x5a?16u:6u,i;char hex[16]="";
 for(i=from;i<to && i<r->size;i++)sprintf(hex+(i-from)*2,"%02X",r->bytes[i]);
 fprintf(stderr,"[collector %lu] ECU index=%s profile=%s\n",(unsigned long)n57_now(),hex,profile);
}
/* Ask for the KWP (1A 80) and UDS (22 F1 50) identification in one session, which stays open on
   success. The shared service finds the route to the ECU. Result as n57_session_query. */
static int identify(N57Session *s,const N57Profile *p,int automatic,N57Response *r,int *kwp)
{
 static const unsigned char req[2][3]={{0x1a,0x80,0},{0x22,0xf1,0x50}},pre[2][3]={{0x5a,0x80,0},{0x62,0xf1,0x50}};
 unsigned protocols=automatic?3u:(p->version==3?1u:2u),k,nrc=0,usual=s->response_ms;int rc=-1,result=2;
 memset(r,0,sizeof *r);
 if(!n57_session_open_shared(s,p->target,(const volatile int*)&stopped)){
  s->response_ms=1000;
  for(k=0;k<2;k++){
   if(!(protocols&(1u<<k)))continue;
   rc=n57_session_query(s,req[k],k?3u:2u,pre[k],k?3u:2u,r);
   if(rc<=0)break;
   if(rc==1){result=1;nrc=r->nrc;}
  }
  s->response_ms=usual;*kwp=k==0;
  if(rc>0){rc=result;r->nrc=nrc;}
  if(rc)n57_session_close(s);
 }
 fprintf(stderr,"[collector %lu] identify ECU=%02X rc=%d nrc=%02X %s bytes=%u\n",
         (unsigned long)n57_now(),p->target,rc,r->nrc,rc?"-":(*kwp?"KWP":"UDS"),r->size);
 return rc;
}
/* Resume after EAGAIN. Snapshots repair dropped values/status/results. */
static void publish(int fd,const char *to,const N57Model *m,const char *status,
                    const char *identity,uint32_t generation,unsigned *cursor)
{
 unsigned burst;
 for(burst=0;burst<8;burst++){
  char b[N57_WIRE_MAX];unsigned slot=*cursor;
  const N57Sample *rpm=&m->sample[N57_RPM],*torque=&m->sample[N57_TORQUE];
  int pair=rpm->quality==N57_VALID && torque->quality==N57_VALID &&
           rpm->stamp==torque->stamp && rpm->source==torque->source;
  if(slot==N57_TORQUE && pair){*cursor=(*cursor+1u)%(N57_BOOST+3u+m->dtc_count);continue;}
  if(slot==N57_RPM && pair)snprintf(b,sizeof b,"N57/1 P %.9g %.9g %lu %u",rpm->value,torque->value,(unsigned long)rpm->stamp,rpm->source);
  else if(slot<N57_BOOST)n57_wire_sample(b,sizeof b,slot,&m->sample[slot]);
  else if(slot==N57_BOOST)snprintf(b,sizeof b,"N57/1 T %.95s",status);
  else if(slot==N57_BOOST+1 && !m->available)snprintf(b,sizeof b,"N57/1 I %.95s",identity);
  else if(slot==N57_BOOST+1)snprintf(b,sizeof b,"N57/1 CAP %llx %u %u %.95s",(unsigned long long)m->available,m->secondary,m->live_only,identity);
  else if(slot==N57_BOOST+2)snprintf(b,sizeof b,"N57/1 LOGSTATE %u %u",m->logging,m->log_error);
  else {
   unsigned at=slot-N57_BOOST-3;
   snprintf(b,sizeof b,"N57/1 D %lu %u %u %.63s",(unsigned long)generation,at,m->dtc_count,
            at<m->dtc_count?m->dtc[at]:"");
  }
  if(n57_ipc_send(fd,to,b))break;
  *cursor=(*cursor+1u)%(N57_BOOST+3u+m->dtc_count);
 }
}
#include "freeze.h"
static void read_dtc(N57Session *s,N57Model *m,int probe,int verified,int ready,const N57Profile *p)
{
 N57Response response;unsigned pos;listed_count=0;m->dtc_count=1;
#ifndef N57_PRODUCTION
 if(m->demo){strcpy(m->dtc[0],"DEMO: ningun codigo real leido");return;}
#endif
 if(!n57_dtc_allowed(probe,verified,ready) || !s->opened || !p->dtc.size){
  fprintf(stderr,"[collector %lu] DTC blocked identify_only=%d verified=%d ready=%d session=%u configured=%u\n",
          (unsigned long)n57_now(),probe,verified,ready,s->opened,(unsigned)(p->dtc.size!=0u));
  strcpy(m->dtc[0],"Se requiere perfil e identidad ECU verificados");return;
 }
 {
  int r=n57_session_query(s,p->dtc.request,p->dtc.size,p->dtc.prefix,p->dtc.prefix_size,&response);
  diag_result("DTC",r,&response);
  if(p->version==3){ /* KWP 58 NN {code16 status}*NN */
   unsigned n=response.size>=2?response.bytes[1]:0;
   if(r || response.size<2 || response.size!=2u+3u*n){strcpy(m->dtc[0],"Lectura no disponible / respuesta rechazada");return;}
   m->dtc_count=0;
   for(pos=2;pos+2<response.size && m->dtc_count<170;pos+=3)
    if(matching_dde(p)){
     unsigned code=response.bytes[pos]*256u+response.bytes[pos+1];
     listed[listed_count++]=code;fault_title(m->dtc[m->dtc_count++],code,response.bytes[pos+2]);
    }else
    snprintf(m->dtc[m->dtc_count++],64,"DTC %02X%02X / estado %02X",response.bytes[pos],response.bytes[pos+1],response.bytes[pos+2]);
   fprintf(stderr,"[collector %lu] DTC records=%u\n",(unsigned long)n57_now(),n);
   if(!m->dtc_count){strcpy(m->dtc[0],"Sin codigos devueltos por la ECU");m->dtc_count=1;}
   return;
  }
  if(!r && (response.size<3 || (response.size-3u)%4u))trace("DTC payload has invalid record length",0,0);
  if(r || response.size<3 || (response.size-3u)%4u){strcpy(m->dtc[0],"Lectura no disponible / respuesta rechazada");return;}
 }
 m->dtc_count=0;
 for(pos=3;pos+3<response.size && m->dtc_count<8;pos+=4)
  snprintf(m->dtc[m->dtc_count++],64,"DTC %02X%02X%02X / estado %02X",response.bytes[pos],response.bytes[pos+1],response.bytes[pos+2],response.bytes[pos+3]);
 fprintf(stderr,"[collector %lu] DTC records=%u\n",(unsigned long)n57_now(),(response.size-3u)/4u);
 if(!m->dtc_count){strcpy(m->dtc[0],"Sin codigos devueltos por la ECU");m->dtc_count=1;}
}
int main(int argc,char **argv)
{
 static N57Model m;N57Profile profile;N57Log log;N57Response response;N57Control control;
 N57Session diag;
 char path[448],ui[96],ctl[96],logdir[448],packet[N57_WIRE_MAX],status[96],identity[96];
 uint32_t now,last_log=0,last_id=0,due[N57_PROFILE_READS],dtc_generation=0;
 /* Per job: times the ECU answered that it does not have it. Kept while the same ECU answers. */
 unsigned char refused[N57_PROFILE_READS],known[64];unsigned known_size=0;
 /* switched: read the other way (direct or F303) since the profile's own way failed. silent: blocks
    in a row without a usable answer, on an ECU that never gave one. */
 unsigned char switched[N57_PROFILE_READS];unsigned silent=0;ReadFault fault[N57_PROFILE_READS];
 unsigned block_ok=0,block_mute=0; /* F303 worked once; F303 left without answer */
 /* length: data bytes of each job's own reply, known after its first read. */
 unsigned char length[N57_PROFILE_READS];N57Group group;unsigned group_limit=N57_GROUP_JOBS,group_failures=0;
 N57Mask need=~(N57Mask)0;unsigned page=0,ready=0,valid_profile=0,next=0,cursor=0,failures=0,retry_ms=0;
 int fd,probe_only,demo,ioc_check,attempted=0,automatic=0;
 unsigned long parent;char *end;
#ifdef N57_PRODUCTION
 if(argc!=6 || strlen(argv[1])>N57_SESSION_MAX || strlen(argv[2])>380 ||
    strlen(argv[3])>380 || strcmp(argv[4],"--real"))return 64;
#else
 if(argc!=6 || strlen(argv[1])>N57_SESSION_MAX || strlen(argv[2])>380 || strlen(argv[3])>380 ||
   (strcmp(argv[4],"--demo") && strcmp(argv[4],"--real") && strcmp(argv[4],"--identify") &&
    strcmp(argv[4],"--moip-check")))return 64;
#endif
 parent=strtoul(argv[5],&end,10);if(!*argv[5] || *end || !parent || parent>0x7fffffffUL)return 64;
#ifdef N57_PRODUCTION
 demo=probe_only=ioc_check=0;
#else
 demo=!strcmp(argv[4],"--demo");probe_only=!strcmp(argv[4],"--identify");
 ioc_check=!strcmp(argv[4],"--moip-check");
#endif
 n57_init(&m,demo);if(!demo)m.available=0;memset(&log,0,sizeof log);memset(due,0,sizeof due);memset(refused,0,sizeof refused);memset(switched,0,sizeof switched);silent=0;memset(fault,0,sizeof fault);memset(length,0,sizeof length);memset(&group,0,sizeof group);memset(&profile,0,sizeof profile);memset(&control,0,sizeof control);
 n57_session_init(&diag);
 strcpy(status,demo?"DEMO - sin conexion al vehiculo":"Falta perfil ECU verificado");
 strcpy(identity,demo?"N57 3.0 / datos simulados":"Sin identificacion verificada");
 signal(SIGTERM,stop);signal(SIGINT,stop);signal(SIGHUP,stop);signal(SIGPIPE,SIG_IGN);
 snprintf(ui,sizeof ui,"%s/ui",argv[1]);snprintf(ctl,sizeof ctl,"%s/ctl",argv[1]);
 snprintf(logdir,sizeof logdir,"%s/logs",argv[2]);fd=n57_ipc_open(ctl);
 if(fd<0){perror("collector: abrir IPC");return 1;}
#ifndef N57_PRODUCTION
 if(ioc_check){
  int result;
  uint32_t started=n57_now();
  n57_diag_trace=trace;
  result=n57_moip_check();
  n57_diag_trace=NULL;
  strcpy(identity,result==N57_MOIP_FAILED?"Sin conexion TCP local":"TCP local conectado y cerrado");
  strcpy(status,result==N57_MOIP_FAILED?"Servicio local sin confirmar":
                result==N57_MOIP_DATA?"Datos recibidos / protocolo sin confirmar":
                result==N57_MOIP_EOF?"El servidor cerro la conexion":
                result==N57_MOIP_QUIET?"Sin datos espontaneos en 400 ms":"Error de lectura tras conectar");
  fprintf(stderr,"[moip] tcp_connected=%u result=%d elapsed_ms=%lu app_tx=0 protocol_unverified=1\n",
          (unsigned)(result!=N57_MOIP_FAILED),result,(unsigned long)(n57_now()-started));
 }else
#endif
 if(!demo){
  int loaded;
  snprintf(path,sizeof path,"%s/%s",probe_only?argv[3]:argv[2],probe_only?"n57-d73-ident.profile":"dde.profile");
  loaded=n57_profile_load(path,&profile,status,sizeof status)==0;
  if(!loaded && !probe_only){ /* also accept the private profile shipped in the app folder */
   snprintf(path,sizeof path,"%s/dde.profile",argv[3]);
   loaded=n57_profile_load(path,&profile,status,sizeof status)==0;
  }
  valid_profile=loaded && (probe_only || profile.verified);
  automatic=!probe_only && valid_profile && profile.target==0x12;
  m.secondary=profile.target==0x13;
  if(!loaded && !probe_only){
   engine_ident_profile(&profile,0x12,1);
   automatic=valid_profile=1;
   strcpy(status,"Identificando ECU");
  }
  fprintf(stderr,"[collector %lu] profile gate: %s\n",(unsigned long)n57_now(),
          !loaded?status:(valid_profile?"accepted":"loaded but unverified"));
  if(!valid_profile)strcpy(status,"Falta perfil ECU verificado / no se consulta el motor");
 }
#ifndef N57_PRODUCTION
 if(!demo && !ioc_check)n57_diag_trace=trace;
#endif
 fprintf(stderr,"collector %s profile=%s valid=%u status=%s\n",argv[4],demo || ioc_check?"-":path,valid_profile,status);
 while(!stopped && (unsigned long)getppid()==parent){
  int n,worked=0;now=n57_now();
  while((n=n57_ipc_recv(fd,packet,sizeof packet))>0 && !stopped && (unsigned long)getppid()==parent){
   unsigned v,op,arg;unsigned long long wide;int used=0;uint32_t id;
   unsigned bank;
   if(sscanf(packet,"N57/1 PAGE %u %llx %u %n",&v,&wide,&bank,&used)==3 &&
      used && !packet[used] && v<N57_PAGES && bank<=1){
    page=v;need=wide;
    if(!demo && !ioc_check && !probe_only && bank!=m.secondary){
     unsigned kwp=profile.version==3;retry_ms=0;
     n57_session_close(&diag);
     m.secondary=bank;m.available=0;ready=0;valid_profile=1;automatic=1;
     next=failures=cursor=0;last_id=now-5000u;
     memset(m.sample,0,sizeof m.sample);memset(due,0,sizeof due);
     m.dtc_count=0;listed_count=0;known_size=0;
     strcpy(identity,"ECU");strcpy(status,"Identificando ECU");
     engine_ident_profile(&profile,0x12u+bank,kwp);
    }
    continue;
   }
   if(sscanf(packet,"N57/1 PAGE %u %llx %n",&v,&wide,&used)==2 && used && !packet[used] && v<N57_PAGES){page=v;need=wide;continue;}
   n=n57_command_accept(&control,packet,&id,&op,&arg);if(n<0)continue;
   if(n==1 && !ioc_check){
    if(op==N57_OP_LOG){
     if(!arg){n57_log_close(&log);m.logging=0;}
     else if(!log.file && !n57_log_open(&log,logdir,10000000u,100000000u)){
      unsigned j;m.logging=1;
      for(j=0;j<N57_PROFILE_READS;j++)if(fault[j].result[0])n57_log_error(&log,n57_now(),fault[j].result,fault[j].request);
     }
     else if(!log.file){m.log_error=1;strcpy(status,"Registro desactivado: error de escritura");}
    }else if(op==N57_OP_EXPORT){
     int r=-1;if(log.file)fflush(log.file);
     if(access("/fs/usb0",W_OK)==0)r=n57_log_export(logdir,"/fs/usb0");
     else if(access("/fs/usb1",W_OK)==0)r=n57_log_export(logdir,"/fs/usb1");
     strcpy(status,r?"No se pudieron exportar registros":"Registros exportados a USB / N57_EXPORT");
    }else if(arg){read_freeze(&diag,&m,&profile,arg,!m.demo && n57_dtc_allowed(probe_only,valid_profile && profile.verified && profile.match_size && profile.dtc.size,ready));dtc_generation=id;cursor=N57_BOOST+3;
    }else {cursor=N57_BOOST+3;read_dtc(&diag,&m,probe_only,(int)(valid_profile && profile.verified && profile.match_size && profile.dtc.size),(int)ready,&profile);dtc_generation=id;}
   }
   snprintf(packet,sizeof packet,"N57/1 A %lu",(unsigned long)id);n57_ipc_send(fd,ui,packet);
  }
  if(stopped || (unsigned long)getppid()!=parent)break;
  if(ready && !probe_only && !diag.opened){
   ready=0;failures=0;last_id=n57_now();
   /* The last values stay until they expire: a quick reconnection does not blank the screen. */
   strcpy(status,"Conexion ECU perdida / reintentando identificacion");
  }
#ifndef N57_PRODUCTION
  if(demo)n57_demo(&m,now);
  else
#endif
  if(valid_profile && !ready && (probe_only?!attempted:(uint32_t)(now-last_id)>=retry_ms)){
   int kwp=0;
   int r=identify(&diag,&profile,automatic,&response,&kwp);last_id=n57_now();attempted=1;
   retry_ms=2000u;
   if(probe_only)n57_session_close(&diag);
   /* The answer decides the protocol; a matching installed profile is kept. */
   if(!r && automatic && (profile.version==3)!=kwp){engine_ident_profile(&profile,profile.target,kwp);known_size=0;}
   if(r && !probe_only){
    strcpy(status,r<0?"Servicio de diagnosis no disponible":"Sin respuesta de la ECU / poner contacto");
   }else
   if(!r){
    const EngineDef *engine=engine_lookup(&response,profile.target);
    int same=known_size && known_size==response.size && !memcmp(known,response.bytes,known_size);
    if(!same)log_identity(&response,engine?engine->name:"-");
#ifdef N57_PRODUCTION
    strcpy(identity,"ECU");
#else
    unsigned j;size_t at=0;
    fputs("ECU_IDENTIFICATION_OK ",stdout);for(j=0;j<response.size;j++)fprintf(stdout,"%02X",response.bytes[j]);fputs("\n",stdout);fflush(stdout);
    for(j=0;j<response.size && j<32;j++)at+=(size_t)snprintf(identity+at,sizeof identity-at,"%02X",response.bytes[j]);
    if(response.size>32)strcat(identity,"...");
#endif
    if(engine)snprintf(identity,sizeof identity,"%s / %s %s",engine->diesel?"DDE":"DME",engine->name,engine->family);
    if(probe_only){ready=1;strcpy(status,"Identificacion recibida / perfil aun sin verificar");}
    else if(same || engine_select(&profile,&response,engine,argv[2],argv[3])){
     if(!same){
      memset(refused,0,sizeof refused);memset(switched,0,sizeof switched);silent=0;
      memset(fault,0,sizeof fault);block_ok=block_mute=0;memset(m.sample,0,sizeof m.sample);
      memset(length,0,sizeof length);memset(&group,0,sizeof group);group_limit=N57_GROUP_JOBS;group_failures=0;
      known_size=response.size<=sizeof known?response.size:0u;memcpy(known,response.bytes,known_size);
     }
     if(!engine)snprintf(identity,sizeof identity,"ECU / %.63s",profile.name);
     m.available=engine_signals(&profile,engine);
     m.live_only=!profile.verified || !profile.dtc.size;
     group.defined=0;
     automatic=0;ready=1;strcpy(status,"ECU identificada / valores de solo lectura");
    }else {m.available=0;valid_profile=0;n57_session_close(&diag);strcpy(status,"ECU sin perfil de lectura compatible");}
   }else if(r==1)snprintf(status,sizeof status,"ECU rechazo la peticion (NRC=%02X)",response.nrc);
   else if(r==4 && response.gateway_nrc)
    snprintf(status,sizeof status,"TAS rechazo la peticion (NRC=%02X)",response.gateway_nrc);
   else if(r==4)strcpy(status,"HSFZ rechazo la peticion (NACK)");
   else if(r==2)strcpy(status,response.ack?"HSFZ ACK recibido / sin respuesta ECU":"Sin ACK ni respuesta valida");
   else strcpy(status,"Error de conexion o respuesta invalida / ver log CFW");
  }else if(ready && !probe_only){
   unsigned checked,wanted[N57_PROFILE_READS],j,i;
   /* Export-only channels are read just while the CSV log runs. */
   N57Mask readable=m.available|(m.logging?N57_EXPORT_MASK:0);
   /* Read only what is on screen; with the CSV log on every signal is recorded. */
   for(j=0;j<profile.job_count;j++)wanted[j]=0xffffffffu;
   for(i=0;i<profile.count;i++){
    unsigned ms;j=profile.reads[i].job;
    if(refused[j]>=2u || !(readable & N57_BIT(profile.reads[i].signal)) ||
       !(m.logging || (need & N57_BIT(profile.reads[i].signal))))continue;
    ms=n57_interval(profile.reads[i].signal,page);if(ms<wanted[j])wanted[j]=ms;
   }
   for(checked=0;checked<profile.job_count;checked++){
    unsigned at=(next+checked)%profile.job_count,interval=wanted[at];
    if(interval!=0xffffffffu && (uint32_t)(now-due[at])>=interval &&
       n57_group_plan(&profile,at,wanted,length,group_limit,&group)>=2u){
     double values[N57_PROFILE_READS];unsigned char valid[N57_PROFILE_READS];int r;unsigned fresh=!group.defined;uint32_t stamp;
     memset(&response,0,sizeof response);
     r=n57_group_read(&diag,&profile,&group,values,valid,&response);stamp=n57_now();
     for(i=0;i<group.count;i++)due[group.job[i]]=stamp;
     next=(at+1u)%profile.job_count;worked=1;
     if(!r){
      failures=group_failures=0;
      for(i=0;i<profile.count;i++)if(valid[i] && (readable>>profile.reads[i].signal&1u))
       n57_sample(&m,profile.reads[i].signal,values[i],stamp,N57_DIAG);
      break;
     }
     {char operation[40];snprintf(operation,sizeof operation,"group of %u values",group.count);diag_result(operation,r,&response);}
     group.defined=0;
     if(r!=1)failures++;
     /* The ECU may have lost the block or a reply may be missed: once is not a reason to change. */
     if((r==1 && response.nrc!=0x21 && fresh) || (r<0 && diag.opened) || ++group_failures>=2u){
      group_limit/=2u;group_failures=0;
      fprintf(stderr,"[collector %lu] values per request limited to %u\n",(unsigned long)n57_now(),group_limit<2u?1u:group_limit);
     }
     if(failures>=3u){n57_session_close(&diag);failures=0;} /* identified again in the next turn */
     break;
    }
    if(interval!=0xffffffffu && (uint32_t)(now-due[at])>=interval){
     double values[N57_PROFILE_READS];int r;
     memset(&response,0,sizeof response);
     r=n57_job_read(&diag,&profile,at,values,&response);
     if(profile.jobs[at].step_count)group.defined=0;
     /* Also when the value was out of range: the reply still tells its size. */
     if(diag.opened && (!r || r<0) && response.size>profile.jobs[at].read.prefix_size && response.size<=3u+255u &&
        !memcmp(response.bytes,profile.jobs[at].read.prefix,profile.jobs[at].read.prefix_size))
      length[at]=(unsigned char)(response.size-profile.jobs[at].read.prefix_size);
     due[at]=n57_now();next=(at+1u)%profile.job_count;
     for(i=0;i<profile.count;i++)if(profile.reads[i].job==at && !r && (readable>>profile.reads[i].signal&1u))
      n57_sample(&m,profile.reads[i].signal,values[i],due[at],N57_DIAG);
     if(r)note_fault(&fault[at],&log,&profile.jobs[at],r,&response);
     else {
      /* This ECU gives the value outside F303 only: a group would fail too. */
      if(switched[at] && !profile.jobs[at].step_count){
       group_limit=1;
       /* F303 got no answer at all: do not wait for the timeouts of the other values. */
       if(block_mute && !block_ok)for(i=0;i<profile.job_count;i++)
        if(!switched[i] && profile.jobs[i].read.request[0]==0x22 && !n57_job_direct(&profile,i))switched[i]=1;
      }else if(profile.jobs[at].step_count && profile.jobs[at].read.request[0]==0x22){block_ok=1;silent=0;}
     }
     {
      int block=profile.jobs[at].step_count && profile.jobs[at].read.request[0]==0x22;
      int no=r==1 && (response.nrc==0x31 || response.nrc==0x11 || response.nrc==0x12 ||
                      ((block || switched[at]) && response.nrc!=0x21));
      if((r==2 || (r<0 && response.size)) && block && !block_ok)silent++;
      if(no || silent>=2u){
       /* The session is fine, so only this job changes. Each job changes its way once. */
       const char *way=block?"trying direct read":"trying dynamic block F303";
       int converted=!switched[at] && !(block?n57_job_direct(&profile,at):n57_job_dynamic(&profile,at));
       if(converted){switched[at]=1;if(block && r!=1)block_mute=1;}
       refused[at]=(unsigned char)(converted?0:refused[at]+1u);silent=0;failures=0;due[at]-=interval;if(converted)next=at;
       fprintf(stderr,"[collector %lu] diagnostic job %u refused rc=%d nrc=%02X: %s\n",(unsigned long)n57_now(),at,
               r,response.nrc,converted?way:refused[at]<2u?"one more try":"disabled");
       worked=1;break;
      }
     }
     /* r<0 with the session open: answered, but the value is out of range. The link is fine. */
     failures=r && !(r<0 && diag.opened)?failures+1u:0u;if(!r)refused[at]=0;
     if(r && failures<3u){
      char operation[40];snprintf(operation,sizeof operation,"diagnostic job %u (retry)",at);
      diag_result(operation,r,&response);
     }else if(r){failures=0;
      char operation[32];snprintf(operation,sizeof operation,"diagnostic job %u",at);
      diag_result(operation,r,&response);
      n57_session_close(&diag);ready=0;last_id=n57_now();
      strcpy(status,"Trabajo ECU rechazado / reintentando identificacion");
     }
     worked=1;break;
    }
   }
  }
  {static char shown[96];if(strcmp(shown,status)){strcpy(shown,status);fprintf(stderr,"[%lu] status: %s\n",(unsigned long)n57_now(),status);}}
  now=n57_now();n57_tick(&m,now);publish(fd,ui,&m,status,identity,dtc_generation,&cursor);
  if(m.logging && (uint32_t)(now-last_log)>=1000u){
   if(n57_log_write(&log,&m,now)){m.logging=0;m.log_error=1;strcpy(status,"Registro detenido: almacenamiento no disponible");}
   last_log=now;
  }
  /* Back-to-back jobs while any is due; idle polling otherwise. */
  n57_sleep(worked?2u:20u);
 }
 n57_session_close(&diag);n57_log_close(&log);n57_ipc_close(fd,ctl);return 0;
}
