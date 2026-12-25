#ifndef N57_DIAG_H
#define N57_DIAG_H
#include "core.h"
#define N57_DIAG_BYTES 512
#define N57_PROFILE_READS 28
#define N57_JOB_STEPS 2
#define N57_REQUEST_BYTES 128
#define N57_TAS_ADDRESS 0xf0u
#define N57_RECEIVE_ERROR (-2)
typedef struct {
 unsigned char request[N57_REQUEST_BYTES],prefix[16];
 unsigned size,prefix_size;
} N57Step;
typedef struct {
 char name[64];
 N57Step read,steps[N57_JOB_STEPS];
 unsigned step_count;
} N57Job;
typedef struct {
 unsigned source,target,size;
 unsigned char bytes[N57_DIAG_BYTES];
} N57DiagFrame;
/* Raw UDS transport, without HSFZ framing. Context and ops remain backend-owned
 * and valid until close. Deadlines are absolute monotonic milliseconds (uint32
 * wrap semantics); callbacks must honor them. send: 0 sent, -1 I/O.
 * receive: 1 frame, 0 timeout/EOF, -1 I/O, N57_RECEIVE_ERROR this request failed
 * but the connection is usable. close releases this open session once.
 * These operations run only on the owning collector thread, never the HMI. */
typedef struct {
 int (*send)(void *ctx,unsigned target,unsigned tester,const unsigned char *request,unsigned size,uint32_t deadline);
 int (*receive)(void *ctx,N57DiagFrame *frame,uint32_t deadline);
 void (*close)(void *ctx);
 /* Optional, instead of send and receive: up to three requests in a row with nothing in between. The frame
  * is the reply to the last one, or the refusal of one before. Clearing a block that is not defined may
  * be refused. Waits timeout_ms for each reply; result as receive. The transport discards late replies. */
 int (*query)(void *ctx,unsigned target,const N57Step *steps,unsigned count,unsigned timeout_ms,N57DiagFrame *frame);
} N57TransportOps;
typedef struct {
 uintptr_t socket;
 unsigned opened,target,tester,assistant; /* assistant=0: direct/raw; F0: TAS carrier */
 unsigned response_ms,pending_ms,total_ms;
 const N57TransportOps *ops;
 void *context;
 /* Attached transports only. sync: identification this ECU answers (0 none, 1 KWP 1A80,
  * 2 UDS 22F150). With it a missed reply leaves the session open and sets stale: the next
  * query first asks for the identification and drops every late reply that precedes it. */
 unsigned sync,stale;
} N57Session;
typedef struct { unsigned char bytes[N57_DIAG_BYTES]; unsigned size, ack, nrc, gateway_nrc; } N57Response;
typedef struct {
 unsigned signal, size, offset, width, little, is_signed,job;
 unsigned char request[16], prefix[16]; unsigned prefix_size;
 double scale, add;
 uint32_t bit_mask; /* 0: numeric; single bit: boolean extraction before scale */
} N57Read;
typedef struct {
 unsigned no_dpf;
 unsigned target,tester,verified,count,match_size,version,job_count;
 unsigned char match[64];
 char name[64], evidence[96];
 N57Read reads[N57_PROFILE_READS];
 N57Job jobs[N57_PROFILE_READS];
 N57Step dtc;
 char provenance[65],reference[41];
} N57Profile;
/* Result: 0 positive, 1 negative, 2 timeout/EOF (possibly ACK-only), -1 malformed/I/O. */
int n57_query(unsigned port,unsigned target,unsigned tester,const unsigned char *req,
              unsigned size,const unsigned char *prefix,unsigned prefix_size,N57Response *out);
int n57_profile_builtin(const char *text,N57Profile *p);
/* Text of a .profile file: unlike the built-in ones it must carry the complete identification of its ECU. */
int n57_profile_parse(const char *text,N57Profile *p,char *error,size_t cap);
int n57_decode(const N57Read *r,const unsigned char *bytes,unsigned size,double *value);
int n57_hex(const char *s,unsigned char *out,unsigned cap);
/* Session is owned by one collector thread. Init once, close on every exit.
 * 4 = gateway NACK. Negative/I/O, timeout and NACK invalidate the connection. */
/* Single localhost connection. No application write, no persistent session. */
enum { N57_MOIP_FAILED=-1, N57_MOIP_QUIET, N57_MOIP_DATA, N57_MOIP_EOF, N57_MOIP_READ_ERROR };
int n57_moip_check(void);
void n57_session_init(N57Session *s);
int n57_session_open(N57Session *s,unsigned port,unsigned target,unsigned tester);
/* Local HSFZ carrier to Tester Assistant F0; target is the inner ECU. Only
 * queries admitted by n57_request_allowed are wrapped; no arbitrary routine31.
 * 4 reports assistant rejection (gateway_nrc), distinct from inner ECU nrc.
 * Wire protocol follows C1A's native TAS client; vehicle route unvalidated. */
int n57_session_open_tas(N57Session *s,unsigned port,unsigned target,unsigned tester);
/* Attach an already-open raw transport. Invalid arguments leave the current
 * session intact; success closes the previous session and retains timeouts. */
int n57_session_attach(N57Session *s,const N57TransportOps *ops,void *context,unsigned target,unsigned tester);
void n57_session_close(N57Session *s);
/* The car through CFW: raw KWP/UDS frames, read-only guard still applies. Only from the collector. */
int n57_session_open_car(N57Session *s,unsigned target);
/* Optional wire trace (car diagnosis): what = "tx", "rx", or a reason. */
extern void (*n57_diag_trace)(const char *what,const unsigned char *bytes,unsigned size);
int n57_session_query(N57Session *s,const unsigned char *req,unsigned size,
                      const unsigned char *prefix,unsigned prefix_size,N57Response *out);
int n57_request_allowed(const unsigned char *req,unsigned size,const unsigned char *pre,unsigned pn);
/* values indexed by profile read, only entries belonging to job are written.
 * Always prepares the job: F303 is shared by other jobs, never cached globally. */
int n57_job_read(N57Session *s,const N57Profile *p,unsigned job,
                 double values[N57_PROFILE_READS],N57Response *response);
/* Several jobs in one request: KWP 2C F0 / 21 F0, UDS 2C 01 F303 / 22 F303 and KWP 2C 10 <id>...,
 * as the BMW ECU files ask for several values. defined: the ECU holds the block of this group;
 * clear it after any other job with steps, a failure or a new connection. */
#define N57_GROUP_JOBS 8
typedef struct {
 unsigned count,defined;
 unsigned char job[N57_GROUP_JOBS],size[N57_GROUP_JOBS]; /* size: data bytes of each job */
} N57Group;
/* Group that contains job, among the jobs with interval[] != 0xffffffff, fastest first, at most
 * limit per group. length[]: data bytes of the job's own reply, 0 while it has not answered.
 * Returns the count; below 2 the job is read on its own. Keeps defined if nothing changed. */
unsigned n57_group_plan(const N57Profile *p,unsigned job,const unsigned *interval,
                        const unsigned char *length,unsigned limit,N57Group *g);
/* As n57_job_read, but a value that cannot be decoded only leaves its valid[] at 0. */
int n57_group_read(N57Session *s,const N57Profile *p,N57Group *g,double values[N57_PROFILE_READS],
                   unsigned char valid[N57_PROFILE_READS],N57Response *response);
/* Turn a direct read (22 <did>) into the same read through the dynamic block F303,
 * for ECUs that reject the direct one. 0 converted, -1 not a direct read of 1..4 bytes. */
int n57_job_dynamic(N57Profile *p,unsigned job);
/* The opposite, for ECUs that reject F303. 0 converted, -1 not a block of one DID read from its start. */
int n57_job_direct(N57Profile *p,unsigned job);
#endif
