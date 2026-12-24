"""POSIX end-to-end tests, also runnable in a local container without network."""
import os
from pathlib import Path
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import unittest

ROOT=Path(__file__).resolve().parents[1]
LIB=ROOT/'third_party/cfw-diag'

@unittest.skipUnless(sys.platform.startswith('linux'),'POSIX process/socket integration runs on Linux')
class RuntimeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp=tempfile.TemporaryDirectory(prefix='n57-integration-')
        cls.out=Path(cls.temp.name)
        subprocess.run(['gcc','-std=gnu99','-D_DEFAULT_SOURCE','-I'+str(ROOT/'include'),
                        *[str(ROOT/'src'/s) for s in ('core.c','control.c','ipc.c','profile.c','transport.c','shared.c','storage.c','collector.c')],
                        '-I'+str(LIB),str(LIB/'client.c'),str(LIB/'moip.c'),'-lm','-o',str(cls.out/'n57-collect')],check=True)
        # The real shared service of CFW, in front of each simulated car.
        subprocess.run(['gcc','-std=gnu99','-I'+str(LIB),str(LIB/'diagd.c'),str(LIB/'moip.c'),'-lpthread',
                        '-o',str(cls.out/'cfwdiagd')],check=True)
        sdk=Path(os.environ.get('CFW_SDK_DIR','/cfw'))
        subprocess.run(['gcc','-std=gnu99','-D_POSIX_C_SOURCE=200809L','-I'+str(ROOT/'include'),
                        '-I'+str(sdk/'include'),*[str(ROOT/'src'/s) for s in ('core.c','control.c','client.c','bmw.c','storage.c','ipc.c','module.c')],
                        str(ROOT/'tests/supervisor_driver.c'),'-lm','-lpthread','-o',str(cls.out/'supervisor')],check=True)

    @classmethod
    def tearDownClass(cls):cls.temp.cleanup()

    def start_service(self):
        service=subprocess.Popen([str(self.out/'cfwdiagd')])
        self.addCleanup(lambda:(service.kill(),service.wait()))
        time.sleep(.3)
        return service

    @classmethod
    def build_renderer(cls):
        sdk=Path(os.environ.get('CFW_SDK_DIR','/cfw'))
        if not (sdk/'lvgl-sdk.json').is_file():sdk=sdk/'out/sdk'
        fake=cls.out/'fake_gfx.c'
        fake.write_text('''#include "cicfw/gfx.h"
#include <stdio.h>
#include <stdlib.h>
static int open_(void **c,int *w,int *h){*c=(void*)1;*w=800;*h=480;return 0;}
static int present_(void *c,const unsigned char *p,unsigned s){(void)c;(void)p;return s<3200?-1:0;}
static int close_(void *c){FILE *f;const char *p=getenv("N57_TRACE_FILE");(void)c;
 if(p && (f=fopen(p,"ab"))){fputs("CLOSE\\n",f);fclose(f);}return 0;}
static int restore_(void){return 0;}
static const CicFwGfxV1 api={1,sizeof(CicFwGfxV1),open_,present_,close_,restore_};
const CicFwGfxV1 *cicfw_gfx_query(void){return &api;}
''')
        subprocess.run(['gcc','-shared','-fPIC','-I'+str(sdk/'include'),str(fake),'-o',str(cls.out/'fake-gfx.so')],check=True)
        subprocess.run(['gcc','-std=c99','-I'+str(sdk/'include'),str(ROOT/'src/restore.c'),
                        '-ldl','-o',str(cls.out/'n57-restore')],check=True)
        sources=[ROOT/'src'/s for s in ('core.c','control.c','client.c','ipc.c','storage.c','ui.c','renderer.c')]
        subprocess.run(['gcc','-std=gnu99','-Os','-DLV_CONF_INCLUDE_SIMPLE',
                        '-I'+str(ROOT/'include'),'-I'+str(sdk/'include/lvgl'),'-I'+str(sdk/'include'),
                        *map(str,sources),str(sdk/'lib/linux/libcicfw-lvgl8.so.1'),
                        '-Wl,-rpath,'+str(sdk/'lib/linux'),'-lm','-ldl','-o',str(cls.out/'n57-render')],check=True)

    def test_renderer_rejects_mismatched_lvgl_before_opening_overlay(self):
        self.build_renderer()
        sdk=Path(os.environ.get('CFW_SDK_DIR','/cfw'))
        if not (sdk/'lvgl-sdk.json').is_file():sdk=sdk/'out/sdk'
        import json
        manifest=json.loads((sdk/'lvgl-sdk.json').read_text())
        contract=manifest['contract'].encode()
        data=(sdk/'lib/linux/libcicfw-lvgl8.so.1').read_bytes()
        self.assertIn(contract,data)
        bad=self.out/'bad-lvgl';bad.mkdir()
        (bad/'libcicfw-lvgl8.so.1').write_bytes(data.replace(contract,b'X'*len(contract)))
        result=subprocess.run([str(self.out/'n57-render'),'--check-lvgl'],
                 env=dict(os.environ,LD_LIBRARY_PATH=str(bad)),capture_output=True,text=True)
        self.assertEqual(result.returncode,78,result.stderr)
        self.assertIn('LVGL incompatible',result.stderr)

    def test_restore_does_not_depend_on_lvgl(self):
        self.build_renderer()
        result=subprocess.run([str(self.out/'n57-restore'),str(self.out/'fake-gfx.so')],
                             capture_output=True,text=True)
        self.assertEqual(result.returncode,0,result.stderr)
        imports=subprocess.check_output(['readelf','-d',str(self.out/'n57-restore')],text=True)
        self.assertNotIn('libcicfw-lvgl',imports)

    def test_renderer_closes_provider_when_supervisor_dies(self):
        self.build_renderer()
        session=self.out/'renderer';session.mkdir();trace=self.out/'renderer-close.txt'
        script=('import subprocess,os,time; '
                'p=subprocess.Popen(['+repr(str(self.out/'n57-render'))+','+repr(str(session))+','+
                repr(str(self.out))+','+repr(str(self.out/'fake-gfx.so'))+',"--demo",str(os.getpid())]); '
                'print(p.pid,flush=True);time.sleep(10)')
        env=dict(os.environ,N57_TRACE_FILE=str(trace))
        broker=subprocess.Popen([sys.executable,'-c',script],stdout=subprocess.PIPE,text=True,env=env)
        pid=int(broker.stdout.readline());broker.stdout.close();time.sleep(.4)
        state=Path(f'/proc/{pid}/stat');self.assertTrue(state.exists() and state.read_text().split()[2]!='Z','renderer did not start')
        broker.kill();broker.wait()
        try:
            deadline=time.monotonic()+3
            while time.monotonic()<deadline and not trace.exists():time.sleep(.05)
            self.assertTrue(trace.exists(),'renderer did not release CFW graphics after parent death')
            self.assertEqual(trace.read_text(),'CLOSE\n')
        finally:
            try:os.kill(pid,signal.SIGKILL)
            except ProcessLookupError:pass

    def test_renderer_stays_alive_before_identification(self):
        self.build_renderer()
        session=self.out/'waiting';session.mkdir()
        with subprocess.Popen([str(self.out/'n57-render'),str(session),str(session),str(self.out/'fake-gfx.so'),
                               '--real',str(os.getpid())],stderr=subprocess.PIPE) as proc:
            time.sleep(1.5)
            self.assertIsNone(proc.poll(),'renderer ended while no ECU was identified')
            proc.terminate();log=proc.communicate(timeout=5)[1]
        self.assertIn(b'shown=1 error=0',log)

    def test_rpm_and_torque_of_one_reply_reach_the_screen(self):
        """The collector sends them as one P packet; the renderer ignored it (N54: no RPM, no power)."""
        self.build_renderer()
        sdk=Path(os.environ.get('CFW_SDK_DIR','/cfw'))
        if not (sdk/'lvgl-sdk.json').is_file():sdk=sdk/'out/sdk'
        source=self.out/'count.c';drawn=self.out/'drawn.txt'
        source.write_text('''#include "cicfw/gfx.h"
#include <stdio.h>
#include <stdlib.h>
static int op(void **c,int *w,int *h){*c=(void*)1;*w=1280;*h=480;return 0;}
static int pr(void *c,const unsigned char *p,unsigned s){FILE *f=fopen(getenv("N57_DRAWN"),"ab");(void)c;(void)p;(void)s;
 if(f){fputc('x',f);fclose(f);}return 0;}
static int cl(void *c){(void)c;return 0;}
static int re(void){return 0;}
static const CicFwGfxV1 api={1,sizeof(CicFwGfxV1),op,pr,cl,re};
const CicFwGfxV1 *cicfw_gfx_query(void){return &api;}
''')
        subprocess.run(['gcc','-shared','-fPIC','-I'+str(sdk/'include'),str(source),'-o',str(self.out/'count.so')],check=True)
        session=self.out/'pair';session.mkdir()
        with socket.socket(socket.AF_UNIX,socket.SOCK_DGRAM) as server:
            server.bind(str(session/'super'))
            with subprocess.Popen([str(self.out/'n57-render'),str(session),str(session),str(self.out/'count.so'),
                                   '--real',str(os.getpid())],stderr=subprocess.DEVNULL,
                                  env=dict(os.environ,N57_DRAWN=str(drawn))) as proc:
                try:
                    time.sleep(1)
                    server.sendto(b'N57/1 CAP 21 0 1 DME / MSD80 N53/N54',str(session/'ui')) # RPM and torque
                    time.sleep(1.5)
                    before=drawn.stat().st_size;time.sleep(.5)
                    self.assertEqual(before,drawn.stat().st_size,'the screen was not idle')
                    server.sendto(b'N57/1 P 2500 300 %d 1'%int(time.monotonic()*1000),str(session/'ui'))
                    time.sleep(1)
                    self.assertGreater(drawn.stat().st_size,before,'RPM and torque were not drawn')
                finally:proc.terminate()

    def test_slow_display_keeps_the_heartbeat(self):
        """E90: a full transfer takes about 1 s, the first one 1.6 s. The supervisor must not see a silence."""
        self.build_renderer()
        sdk=Path(os.environ.get('CFW_SDK_DIR','/cfw'))
        if not (sdk/'lvgl-sdk.json').is_file():sdk=sdk/'out/sdk'
        source=self.out/'slow.c'
        source.write_text('''#include "cicfw/gfx.h"
#include <unistd.h>
static int first=1;
static int op(void **c,int *w,int *h){*c=(void*)1;*w=1280;*h=480;return 0;}
static int pr(void *c,const unsigned char *p,unsigned s){(void)c;(void)p;(void)s;usleep(first?1600000:1050000);first=0;return 0;}
static int rr(void *c,const unsigned char *p,unsigned s,int x,int y,int w,int h){(void)c;(void)p;(void)s;(void)x;(void)y;
 usleep((unsigned)((double)w*h/614400*1050000));return 0;}
static int cl(void *c){(void)c;return 0;}
static int re(void){return 0;}
static const CicFwGfxV1 api={1,sizeof(CicFwGfxV1),op,pr,cl,re,rr};
const CicFwGfxV1 *cicfw_gfx_query(void){return &api;}
''')
        subprocess.run(['gcc','-shared','-fPIC','-I'+str(sdk/'include'),str(source),'-o',str(self.out/'slow.so')],check=True)
        session=self.out/'slow';session.mkdir()
        with socket.socket(socket.AF_UNIX,socket.SOCK_DGRAM) as server:
            server.bind(str(session/'super'));server.settimeout(8)
            proc=subprocess.Popen([str(self.out/'n57-render'),str(session),str(session),str(self.out/'slow.so'),
                                   '--real',str(os.getpid())],stderr=subprocess.DEVNULL)
            try:
                start=last=time.monotonic();gap=0;ready=False;stage=0
                while time.monotonic()-start<9:
                    packet=server.recv(512)
                    now=time.monotonic()
                    if ready:gap=max(gap,now-last)
                    ready=True;last=now
                    if packet.startswith(b'N57/1 READY') and not stage:
                        stage=1;server.sendto(b'N57/1 LANG es',str(session/'ui'))
                    if stage==1 and now-start>3:
                        stage=2;server.sendto(b'N57/1 CAP 7fff 0 1 DDE / D73N57B0 N57',str(session/'ui'))
            finally:
                proc.terminate();proc.wait()
        self.assertEqual(stage,2)
        self.assertLess(gap,2.0,'the renderer was silent for %.1f s'%gap)

    def test_backpressure_recovers_snapshots_and_commands_are_deduplicated(self):
        session=self.out/'pressure';session.mkdir();data=self.out/'pressure-data';data.mkdir()
        ui=socket.socket(socket.AF_UNIX,socket.SOCK_DGRAM);ui.bind(str(session/'ui'));ui.settimeout(.2)
        process=subprocess.Popen([str(self.out/'n57-collect'),str(session),str(data),str(data),'--demo',str(os.getpid())])
        try:
            time.sleep(.5)  # Deliberately fill the receiver queue.
            seen=set();kinds=set();deadline=time.monotonic()+2
            while time.monotonic()<deadline and (len(seen)<26 or not {'T','I','LOGSTATE'}<=kinds):
                try:parts=ui.recv(192).decode().split()
                except socket.timeout:continue
                kinds.add(parts[1])
                if parts[1] in ('S','X'):seen.add(int(parts[2]))
                if parts[1]=='P':seen.update((0,5))
            self.assertEqual(seen,set(range(32)))
            self.assertTrue({'T','CAP','LOGSTATE'}<=kinds)
            self.assertIn('P',kinds,'paired acquisition was split by publication/backpressure')
            for command in (b'N57/1 C 1 LOG 1',b'N57/1 C 2 DTC'):
                ack=command.split()[2];deadline=time.monotonic()+3
                while time.monotonic()<deadline:
                    ui.sendto(command,str(session/'ctl'))
                    try:message=ui.recv(192)
                    except socket.timeout:continue
                    if message==b'N57/1 A '+ack:break
                else:self.fail('command was not acknowledged after retry')
            self.assertEqual(len(list((data/'logs').glob('session-*.csv'))),1)
        finally:process.terminate();process.wait(timeout=4);ui.close()

    def test_collector_exits_when_supervisor_dies(self):
        session=self.out/'orphan';session.mkdir()
        script=('import subprocess,os,time; '
                'p=subprocess.Popen(['+repr(str(self.out/'n57-collect'))+','+repr(str(session))+','+
                repr(str(self.out))+','+repr(str(self.out))+',"--demo",str(os.getpid())]); '
                'print(p.pid,flush=True);time.sleep(10)')
        broker=subprocess.Popen([sys.executable,'-c',script],stdout=subprocess.PIPE,text=True)
        pid=int(broker.stdout.readline());broker.stdout.close();time.sleep(.2)
        state=Path(f'/proc/{pid}/stat');self.assertTrue(state.exists() and state.read_text().split()[2]!='Z','collector did not start')
        broker.kill();broker.wait()
        try:
            deadline=time.monotonic()+3
            while time.monotonic()<deadline:
                p=Path(f'/proc/{pid}/stat')
                if not p.exists() or p.read_text().split()[2]=='Z':break
                time.sleep(.05)
            else:self.fail('collector remained alive after supervisor death')
        finally:
            try:os.kill(pid,signal.SIGKILL)
            except ProcessLookupError:pass

    def test_bmw_pages_use_the_collector_without_the_renderer(self):
        binary=self.out/'bin-bmw';binary.mkdir();data=self.out/'data-bmw'
        (binary/'n57-collect').write_text('#!'+sys.executable+'\n'+'''
import socket,sys,time
from pathlib import Path
base=Path(sys.argv[1]);log=Path(__file__).parent/'runs.txt'
with log.open('a') as f:f.write('START\\n')
s=socket.socket(socket.AF_UNIX,socket.SOCK_DGRAM);s.bind(str(base/'ctl'));s.settimeout(.03)
while True:
    for p in (b'CAP fffff 0 0 DDE / test',b'T ECU identificada / valores de solo lectura',b'P 1500 200 %d 1'%int(time.monotonic()*1000)):
        try:s.sendto(b'N57/1 '+p,str(base/'ui'))
        except OSError:pass
    try:
        with log.open('a') as f:f.write(s.recv(192).decode()+'\\n')
    except socket.timeout:pass
''')
        (binary/'n57-collect').chmod(0o755)
        for name in ('n57-render','n57-restore'):
            (binary/name).write_text('#!/bin/sh\necho GRAPHIC >> "$(dirname "$0")/runs.txt"\n');(binary/name).chmod(0o755)
        subprocess.run([str(self.out/'supervisor'),str(binary),str(data),'bmw'],check=True,timeout=12)
        lines=(binary/'runs.txt').read_text().splitlines()
        self.assertEqual(lines.count('START'),1,lines);self.assertNotIn('GRAPHIC',lines)
        self.assertTrue(any(x.startswith('N57/1 PAGE 0 ') for x in lines),lines)
        self.assertTrue(any(x.startswith('N57/1 PAGE 1 ') for x in lines),lines)
        self.assertEqual([p for p in data.iterdir() if p.name.startswith('run-')],[])

    def test_supervisor_failure_focus_and_startup_queue(self):
        for scenario in ('failure','focus','queue'):
            binary=self.out/('bin-'+scenario);binary.mkdir();data=self.out/('data-'+scenario)
            script='#!'+sys.executable+'\n'+'''
import os,socket,sys,time
from pathlib import Path
if len(sys.argv)>1 and sys.argv[1]=='--restore':sys.exit(0)
base=Path(sys.argv[1]);log=Path(__file__).parent/'runs.txt'
with log.open('a') as f:f.write('START\\n')
if Path(__file__).parent.name=='bin-failure':sys.exit(1)
assert sys.argv[4]=='--real'
s=socket.socket(socket.AF_UNIX,socket.SOCK_DGRAM);s.bind(str(base/'ui'));s.settimeout(.03)
s.sendto(b'N57/1 READY',str(base/'super'))
while True:
    s.sendto(b'N57/1 ALIVE',str(base/'super'))
    try:
        packet=s.recv(192)
        with log.open('a') as f:f.write(packet.decode()+'\\n')
    except socket.timeout:pass
'''
            (binary/'n57-render').write_text(script);(binary/'n57-render').chmod(0o755)
            (binary/'n57-collect').write_text('#!'+sys.executable+'\nimport time\ntime.sleep(10)\n')
            (binary/'n57-collect').chmod(0o755)
            subprocess.run([str(self.out/'supervisor'),str(binary),str(data),scenario],check=True,timeout=8)
            lines=(binary/'runs.txt').read_text().splitlines()
            self.assertEqual(lines.count('START'),2 if scenario=='focus' else 1,lines)
            if scenario!='failure':self.assertIn('N57/1 LANG en',lines)
            if scenario=='queue':self.assertIn('N57/1 K 8 1 1',lines)

    def test_supervisor_starts_when_shmem_rejects_session_directories(self):
        # CIC /tmp points at /dev/shmem. Reproduce the failed mkdir boundary
        # seen before IPC/spawn in the 0.2.4 car logs, rather than testing LVGL.
        shim=self.out/'deny_shmem.c'
        shim.write_text('''#define _GNU_SOURCE
#include <dlfcn.h>
#include <sys/stat.h>
#include <errno.h>
#include <string.h>
int mkdir(const char *p, mode_t mode) {
    int (*next)(const char *, mode_t) = dlsym(RTLD_NEXT, "mkdir");
    if (!strncmp(p,"/tmp/n57-",9) && p[9]>='0' && p[9]<='9') {
        errno=ENOSYS; return -1;
    }
    return next(p,mode);
}
''')
        library=self.out/'deny_shmem.so'
        subprocess.run(['gcc','-shared','-fPIC',str(shim),'-ldl','-o',str(library)],check=True)
        binary=self.out/'bin-shmem';binary.mkdir();data=self.out/'data-shmem'
        (binary/'n57-render').write_text('#!'+sys.executable+'\n'+'''
import socket,sys,time
from pathlib import Path
base=Path(sys.argv[1])
(Path(__file__).parent/'session.txt').write_text(str(base))
s=socket.socket(socket.AF_UNIX,socket.SOCK_DGRAM);s.bind(str(base/'ui'))
while True:
    s.sendto(b'N57/1 ALIVE',str(base/'super'));time.sleep(.03)
''')
        (binary/'n57-render').chmod(0o755)
        (binary/'n57-collect').write_text('#!'+sys.executable+'\nimport time\ntime.sleep(10)\n')
        (binary/'n57-collect').chmod(0o755)
        result=subprocess.run([str(self.out/'supervisor'),str(binary),str(data),'shmem'],
                              env=dict(os.environ,LD_PRELOAD=str(library)),
                              capture_output=True,text=True,timeout=8)
        self.assertEqual(result.returncode,0,result.stderr)
        session=Path((binary/'session.txt').read_text())
        self.assertEqual(session.parent,data)
        self.assertFalse(session.exists(),'private IPC directory not removed on shutdown')

    def test_moip_session(self):
        session=self.out/'moip';session.mkdir()
        with socket.socket(socket.AF_UNIX,socket.SOCK_DGRAM) as ui, socket.socket() as server, socket.socket() as hsfz:
            ui.bind(str(session/'ui'));ui.settimeout(2)
            for listener,port in [(server,10200),(hsfz,6801)]:
                listener.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1)
                listener.bind(('127.0.0.1',port));listener.listen(2);listener.settimeout(2)
            args=[str(self.out/'n57-collect'),str(session),str(session),str(session),'--moip-check',str(os.getpid())]
            with subprocess.Popen(args,stderr=subprocess.PIPE) as process:
                try:
                    conn,_=server.accept()
                    with conn:
                        conn.settimeout(2)
                        conn.sendall(b'fixture')
                        self.assertEqual(conn.recv(1),b'')
                    ui.sendto(b'N57/1 C 1 DTC',str(session/'ctl'))
                    packets=[ui.recv(256) for _ in range(64)]
                    self.assertIn(b'N57/1 I TCP local conectado y cerrado',packets)
                    self.assertIn(b'N57/1 T Datos recibidos / protocolo sin confirmar',packets)
                    for listener in (server,hsfz):
                        listener.settimeout(.2)
                        with self.assertRaises(socket.timeout):listener.accept()
                finally:
                    process.terminate()
                    log=process.communicate(timeout=3)[1]
                self.assertEqual(log.count(b'[moip] tcp_connected=1'),1)
                self.assertIn(b'app_tx=0',log)
                self.assertNotIn(b'fixture',log)

    def simulated_car(self,answer):
        """MOIP server that offers 06/FA. answer(request) -> reply as hex, None for silence, or 'close'."""
        requests=[];done=threading.Event();server=socket.socket()
        server.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1)
        server.bind(('127.0.0.1',10200));server.listen(4);server.settimeout(.1);self.start_service()
        def packet(body):return struct.pack('>H',len(body)+2)+body
        def exact(c,n):
            out=b''
            while len(out)<n:
                part=c.recv(n-len(out))
                if not part:raise EOFError
                out+=part
            return out
        def serve():
            while not done.is_set():
                try:c,_=server.accept()
                except socket.timeout:continue
                with c:
                    c.sendall(packet(bytes.fromhex('0304'))+packet(bytes.fromhex('02db000002000a000c0004000006fa')))
                    try:
                        while True:
                            body=exact(c,struct.unpack('>H',exact(c,2))[0]-2)
                            if body[:2]!=b'\x02\xdb':continue
                            q=body[12:].hex();requests.append(q);h=answer(q)
                            if h=='close':break
                            if h:c.sendall(packet(bytes([2,0xdb,0,0,6,0xfa,0,0x50,0x0c,0,0x12,0xfa])+bytes.fromhex(h)))
                    except (EOFError,ConnectionError):pass
        thread=threading.Thread(target=serve,daemon=True);thread.start()
        self.addCleanup(lambda:(done.set(),thread.join(2),server.close()))
        return requests

    def test_identification_mode_never_reads_dtc(self):
        session=self.out/'identify';session.mkdir()
        data=self.out/'data';data.mkdir(exist_ok=True)
        (data/'n57-d73-ident.profile').write_text((ROOT/'profiles/n57-d73-ident.profile').read_text())
        ui=socket.socket(socket.AF_UNIX,socket.SOCK_DGRAM);ui.bind(str(session/'ui'));ui.settimeout(3)
        requests=self.simulated_car(lambda q:'62f150010203' if q=='22f150' else '7f%s12'%q[:2])
        process=subprocess.Popen([str(self.out/'n57-collect'),str(session),str(data),str(data),'--identify',str(os.getpid())],stdout=subprocess.DEVNULL)
        try:
            deadline=time.monotonic()+10
            while '22f150' not in requests and time.monotonic()<deadline:
                try:ui.recv(192)
                except socket.timeout:pass
            self.assertIn('22f150',requests,'identification query was not sent')
            for _ in range(3):ui.sendto(b'N57/1 C 1 DTC',str(session/'ctl'));time.sleep(.1)
            self.assertEqual(set(requests),{'1a80','22f150'})   # 1a80: the service looks for the route
        finally:
            process.terminate();process.wait(timeout=4);ui.close()

    def test_real_jobs_reidentify_and_prepare_after_disconnect(self):
        from test_jobs import PROFILE
        session=self.out/'real-jobs';session.mkdir();data=self.out/'real-data';data.mkdir()
        (data/'dde.profile').write_text(PROFILE)
        ui=socket.socket(socket.AF_UNIX,socket.SOCK_DGRAM);ui.bind(str(session/'ui'));ui.settimeout(.2)
        reads=[]
        def answer(q):
            if q=='22f303':
                reads.append(q)
                if len(reads)==1:return 'close'
            return {'22f150':'62f150010203','2c03f303':'6c03f303','2c01f3031234010212350102':'6c01f303',
                    '22f303':'62f303177004b0','19020c':'5902ff1234560c'}.get(q,'7f%s12'%q[:2])
        requests=self.simulated_car(answer)
        process=subprocess.Popen([str(self.out/'n57-collect'),str(session),str(data),str(data),'--real',str(os.getpid())],stdout=subprocess.DEVNULL)
        try:
            deadline=time.monotonic()+20;seen=False
            while time.monotonic()<deadline:
                try:packet=ui.recv(192)
                except socket.timeout:continue
                if len(reads)>1:ui.sendto(b'N57/1 C 1 DTC',str(session/'ctl'))
                if b'DTC 123456 / estado 0C' in packet:seen=True;break
            self.assertTrue(seen,requests)
            block=['2c03f303','2c01f3031234010212350102','22f303']
            at=[i for i,q in enumerate(requests) if q=='22f303'][:2]
            for i in at:self.assertEqual(requests[i-2:i+1],block,requests)   # defined again after the lost connection
            self.assertIn('22f150',requests[at[0]:at[1]],'values read before the ECU was identified again')
            self.assertEqual(requests.count('19020c'),1)
        finally:
            process.terminate();process.wait(timeout=4);ui.close()

    def test_refused_reads_use_the_dynamic_block_or_are_disabled(self):
        """F10 diesel, 2026-12-22: only 06/FA answers and every direct 22 <did> gets NRC 31."""
        session=self.out/'refused';session.mkdir();data=self.out/'refused-data';data.mkdir()
        ui=socket.socket(socket.AF_UNIX,socket.SOCK_DGRAM);ui.bind(str(session/'ui'));ui.settimeout(.2)
        requests=[];errors=[];done=threading.Event()
        server=socket.socket();server.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1)
        server.bind(('127.0.0.1',10200));server.listen(4);server.settimeout(.2);self.start_service()
        def packet(body):return struct.pack('>H',len(body)+2)+body
        def exact(c,n):
            out=b''
            while len(out)<n:
                part=c.recv(n-len(out))
                if not part:raise EOFError
                out+=part
            return out
        def answer(q,state):
            if q=='22f150':return '62f1500f17b0'
            if q=='2c03f303':
                known=state.pop('did',None);return '6c03f303' if known else '7f2c31'
            if q.startswith('2c01f303'):
                if q[8:12]=='4232':return '7f2c31'          # the pedal does not exist at all
                state['did']=q[8:];return '6c01f303'
            if q=='22f303':
                entries=state['did'];plausible={'4cf0':'8000','4517':'2710','45d4':'8000','48a5':'5556','44f8':'5556','44fa':'5556','44ed':'5556',
                    '5591':'8000','5592':'8000','5593':'8000','5594':'8000','44bd':'0000','44be':'0000','44bf':'00000000'}
                return '62f303'+''.join(plausible.get(entries[i:i+4],'20'*int(entries[i+6:i+8],16)) for i in range(0,len(entries),8))
            return '7f%s31'%q[:2]
        def serve():
            try:
                while not done.is_set():
                    try:c,_=server.accept()
                    except socket.timeout:continue
                    state={}
                    with c:
                        c.sendall(packet(bytes.fromhex('0304'))+packet(bytes.fromhex('02db000002000a000c0004')+bytes.fromhex('000006fa')))
                        try:
                            while True:
                                body=exact(c,struct.unpack('>H',exact(c,2))[0]-2)
                                if body[:2]!=b'\x02\xdb':continue
                                tester,target,q=body[10],body[11],body[12:].hex()
                                if (tester,target)!=(0xfa,0x12):continue
                                requests.append(q)
                                reply=bytes.fromhex(answer(q,state))
                                c.sendall(packet(bytes([2,0xdb,0,0,6,tester,0,0x50,0x0c,0,target,tester])+reply))
                        except (EOFError,ConnectionError):pass
            except Exception as e:errors.append(e)
        thread=threading.Thread(target=serve,daemon=True);thread.start()
        log=open(self.out/'refused.log','w+b')
        process=subprocess.Popen([str(self.out/'n57-collect'),str(session),str(data),str(data),'--real',str(os.getpid())],
                                 stdout=subprocess.DEVNULL,stderr=log)
        try:
            deadline=time.monotonic()+20
            while time.monotonic()<deadline and requests.count('2c01f30342320102')<2:
                try:ui.recv(256)
                except socket.timeout:pass
            settle=time.monotonic()+4
            while time.monotonic()<settle:
                try:ui.recv(256)
                except socket.timeout:pass
        finally:
            process.terminate();process.wait(timeout=4);done.set();thread.join(2);server.close();ui.close()
            log.seek(0);text=log.read().decode(errors='replace');log.close()
        if errors:raise errors[0]
        self.assertIn('ECU index=0F17B0 profile=D73N57E0',text)
        self.assertEqual(requests.count('224517'),1,text)              # direct read asked once
        self.assertGreaterEqual(requests.count('2c01f30345170102'),1,text)  # then through F303, alone and with others
        self.assertTrue(any(len(q)>16 and '45170102' in q for q in requests if q.startswith('2c01f303')),text)
        self.assertFalse(any(len(q)>16 and '42320102' in q for q in requests),'a missing value joined a group')
        self.assertEqual(requests.count('2c01f30342320102'),2,text)    # pedal: disabled after two refusals
        self.assertIn('disabled',text)
        self.assertEqual(requests.count('22f150'),1,'the session was dropped\n'+text)

    def petrol_f303(self,name,block):
        """N55 MEVD172Y. block answers the F303 definition; every value also exists as 22 <did>."""
        session=self.out/name;session.mkdir();data=self.out/(name+'-data');data.mkdir()
        ui=socket.socket(socket.AF_UNIX,socket.SOCK_DGRAM);ui.bind(str(session/'ui'));ui.settimeout(.2)
        dids={'4201':'6400','4205':'3000','4402':'00b8','4600':'0400','4a49':'0064','5889':'1000'}
        requests=[];errors=[];done=threading.Event()
        server=socket.socket();server.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1)
        server.bind(('127.0.0.1',10200));server.listen(4);server.settimeout(.2);self.start_service()
        def packet(body):return struct.pack('>H',len(body)+2)+body
        def exact(c,n):
            out=b''
            while len(out)<n:
                part=c.recv(n-len(out))
                if not part:raise EOFError
                out+=part
            return out
        def answer(q):
            if q=='22f150':return '62f1500f1910'
            if q=='224000':
                d=bytearray(60);d[10:12]=b'\x0a\x00';d[18]=88;d[19]=176;return '624000'+d.hex()  # 640 rpm, 18 C, 84 C
            if q=='2c03f303':return '7f2c31'
            if q.startswith('2c01f303'):return block
            if q[:2]=='22' and q[2:] in dids:return '62'+q[2:]+dids[q[2:]]
            return '7f%s31'%q[:2]
        def serve():
            try:
                while not done.is_set():
                    try:c,_=server.accept()
                    except socket.timeout:continue
                    with c:
                        c.sendall(packet(bytes.fromhex('0304'))+packet(bytes.fromhex('02db000002000a000c0004000006fa')))
                        try:
                            while True:
                                body=exact(c,struct.unpack('>H',exact(c,2))[0]-2)
                                if body[:2]==b'\x01\x00':c.sendall(packet(bytes.fromhex('02db000002000a000c0000')));continue
                                if body[:2]!=b'\x02\xdb':continue
                                tester,target,q=body[10],body[11],body[12:].hex()
                                if (tester,target)!=(0xfa,0x12):continue
                                requests.append(q);h=answer(q)
                                if h:c.sendall(packet(bytes([2,0xdb,0,0,6,tester,0,0x50,0x0c,0,target,tester])+bytes.fromhex(h)))
                        except (EOFError,ConnectionError):pass
            except Exception as e:errors.append(e)
        thread=threading.Thread(target=serve,daemon=True);thread.start()
        log=open(self.out/(name+'.log'),'w+b')
        process=subprocess.Popen([str(self.out/'n57-collect'),str(session),str(data),str(data),'--real',str(os.getpid())],
                                 stdout=subprocess.DEVNULL,stderr=log)
        want={2,3,4,26,27,29};values={};sent=False;end=time.monotonic()+45
        try:
            while time.monotonic()<end:
                try:p=ui.recv(256).decode().split()
                except socket.timeout:continue
                if p[1]=='S':values.setdefault(int(p[2]),set()).add(round(float(p[3]),1))
                if not sent and want<=set(values):         # the log starts after the refusals
                    sent=True;ui.sendto(b'N57/1 C 1 LOG 1',str(session/'ctl'));end=time.monotonic()+3
        finally:
            process.terminate();process.wait(timeout=20);done.set();thread.join(4);server.close();ui.close()
            log.seek(0);text=log.read().decode(errors='replace');log.close()
        if errors:raise errors[0]
        self.assertIn('profile=MEVD172Y',text)
        self.assertEqual({k:values.get(k) for k in want},{2:{90.0},3:{960.0},4:{1000.0},26:{10.0},27:{1.0},29:{25.0}},text)
        self.assertNotIn('disabled',text)
        self.assertFalse(any(q.startswith('2c01f303') and len(q)>16 for q in requests),'grouped again through F303')
        csv=''.join(f.read_text() for f in sorted(data.rglob('session-*.csv')))
        self.assertRegex(csv,r'\n\d+,2,90(\.0+)?,C,1,1\n')
        return requests,text,csv

    def test_refused_block_is_read_directly(self):
        requests,text,csv=self.petrol_f303('direct','7f2c31')
        self.assertEqual(sum(q.startswith('2c01f303') for q in requests),6,'one refusal per value is enough\n'+text)
        self.assertEqual(requests.count('22f150'),1,'the session was dropped\n'+text)
        self.assertEqual(csv.count(',error,NRC 31,2C01F303'),6,csv[:600])

    def test_unanswered_block_is_read_directly(self):
        requests,text,csv=self.petrol_f303('silent','')
        self.assertIn('trying direct read',text)
        self.assertIn(',error,no reply,2C01F303',csv)
        self.assertLessEqual(sum(q.startswith('2c01f303') for q in requests),7,'every value waited for its own timeouts\n'+text)

    def test_missed_replies_keep_the_session_and_never_mix_values(self):
        """E92 N55 (MEVD176K), 2026-12-22: single replies are missed. Every block is read as 21 F0 -> 61 F0,
        so a late reply looks like the answer to the next job."""
        session=self.out/'missed';session.mkdir();data=self.out/'missed-data';data.mkdir()
        ui=socket.socket(socket.AF_UNIX,socket.SOCK_DGRAM);ui.bind(str(session/'ui'));ui.settimeout(.2)
        blocks={'02420101':'6400','02420501':'3000','02440201':'00b8','02460001':'0400','01580e01':'14','02588901':'1000'}
        ident='5a80'+'00'*8+'000159512012'+'00'*44
        state={'connections':0,'idents':[],'reads':0,'faults':[],'defined':[]};errors=[];done=threading.Event()
        server=socket.socket();server.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1)
        server.bind(('127.0.0.1',10200));server.listen(4);server.settimeout(.2);self.start_service()
        def packet(body):return struct.pack('>H',len(body)+2)+body
        def exact(c,n):
            out=b''
            while len(out)<n:
                part=c.recv(n-len(out))
                if not part:raise EOFError
                out+=part
            return out
        def serve():
            try:
                while not done.is_set():
                    try:c,_=server.accept()
                    except socket.timeout:continue
                    state['connections']+=1;state['idents'].append(0);block=None
                    with c:
                        c.sendall(packet(bytes.fromhex('0304'))+packet(bytes.fromhex('02db000002000a000c0004000006fa')))
                        try:
                            while True:
                                body=exact(c,struct.unpack('>H',exact(c,2))[0]-2)
                                if body[:2]==b'\x01\x00':            # registered: farewell of the previous session
                                    c.sendall(packet(bytes.fromhex('02db000002000a000c0000')));continue
                                if body[:2]!=b'\x02\xdb':continue
                                q=body[12:].hex();head=bytes([2,0xdb,0,0,6,0xfa,0,0x50])
                                def reply(h):c.sendall(packet(head+bytes([0x0c,0,0x12,0xfa])+bytes.fromhex(h)))
                                if q=='1a80':state['idents'][-1]+=1;reply(ident)
                                elif q=='2cf004':reply('6cf0')
                                elif q.startswith('2cf002'):
                                    entries=[q[i:i+12] for i in range(4,len(q),12)];state['defined'].append(len(entries))
                                    block=''.join(blocks[e[4:]] for e in entries);reply('6cf0')
                                elif q=='224000':reply('7f2212')
                                elif q=='21f0':
                                    state['reads']+=1;r=state['reads']
                                    if r==8:state['faults'].append('lost')
                                    elif r==14:state['faults'].append('late');time.sleep(2.4);reply('61f0'+block)
                                    elif r==20:state['faults'].append('most');c.sendall(packet(head+bytes([0x0f,0,0x20])))
                                    elif r==26:state['faults'].append('closed');break
                                    else:reply('61f0'+block)
                        except (EOFError,ConnectionError):pass
            except Exception as e:errors.append(e)
        thread=threading.Thread(target=serve,daemon=True);thread.start()
        log=open(self.out/'missed.log','w+b')
        process=subprocess.Popen([str(self.out/'n57-collect'),str(session),str(data),str(data),'--real',str(os.getpid())],
                                 stdout=subprocess.DEVNULL,stderr=log)
        values={};blanked=[]
        try:
            deadline=time.monotonic()+40
            while time.monotonic()<deadline and state['reads']<40:
                try:p=ui.recv(256).decode().split()
                except socket.timeout:continue
                if p[1]=='S':values.setdefault(int(p[2]),set()).add(float(p[3]))
                elif p[1]=='X' and int(p[2]) in values:blanked.append(int(p[2]))
        finally:
            process.terminate();process.wait(timeout=20);done.set();thread.join(4);server.close();ui.close()
            log.seek(0);text=log.read().decode(errors='replace');log.close()
        if errors:raise errors[0]
        self.assertEqual(state['faults'],['lost','late','most','closed'],text)
        self.assertGreaterEqual(state['reads'],40,text)
        self.assertEqual(state['connections'],2,'only the closed connection is reopened\n'+text)
        self.assertEqual(state['idents'][0],5,text)                    # route, identification and one per missed reply
        self.assertEqual({k:values.get(k) for k in (2,3,4)},{2:{90.0},3:{960.0},4:{1000.0}},text)
        self.assertEqual(blanked,[],text)
        self.assertEqual(state['defined'][:7],[1]*6+[6],'read alone once, then together')
        self.assertEqual(set(state['defined'][6:]),{6},text)
        self.assertLess(len(state['defined']),state['reads']-15,'the block is defined again for every read')
        self.assertNotIn('open failed',text);self.assertIn('MOST error 20',text)

    def test_values_per_request_follow_what_the_ecu_accepts(self):
        """E90 diesel (D73N57B0): 2C 10 <id>... answers the values in order. This one refuses more than eight ids."""
        session=self.out/'ids';session.mkdir();data=self.out/'ids-data';data.mkdir()
        ui=socket.socket(socket.AF_UNIX,socket.SOCK_DGRAM);ui.bind(str(session/'ui'));ui.settimeout(.2)
        ids={'1881':'0e10','0005':'7d','0458':'4650','0454':'0000','0c1c':'8000','076d':'4000','07d1':'6400'}
        requests=[];errors=[];done=threading.Event()
        server=socket.socket();server.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1)
        server.bind(('127.0.0.1',10200));server.listen(4);server.settimeout(.2);self.start_service()
        def packet(body):return struct.pack('>H',len(body)+2)+body
        def exact(c,n):
            out=b''
            while len(out)<n:
                part=c.recv(n-len(out))
                if not part:raise EOFError
                out+=part
            return out
        def serve():
            try:
                while not done.is_set():
                    try:c,_=server.accept()
                    except socket.timeout:continue
                    with c:
                        c.sendall(packet(bytes.fromhex('0304'))+packet(bytes.fromhex('02db000002000a000c0004000006fa')))
                        try:
                            while True:
                                body=exact(c,struct.unpack('>H',exact(c,2))[0]-2)
                                if body[:2]!=b'\x02\xdb':continue
                                q=body[12:].hex();requests.append(q);asked=[q[i:i+4] for i in range(4,len(q),4)]
                                if q=='1a80':h='5a80'+'00'*8+'001057440000'+'00'*44
                                elif q[:4]=='2c10':h='7f2c31' if len(asked)>8 else '6c10'+''.join(ids.get(i,'2000') for i in asked)
                                else:h='7f%s11'%q[:2]
                                c.sendall(packet(bytes([2,0xdb,0,0,6,0xfa,0,0x50,0x0c,0,0x12,0xfa])+bytes.fromhex(h)))
                        except (EOFError,ConnectionError):pass
            except Exception as e:errors.append(e)
        thread=threading.Thread(target=serve,daemon=True);thread.start()
        log=open(self.out/'ids.log','w+b')
        process=subprocess.Popen([str(self.out/'n57-collect'),str(session),str(data),str(data),'--real',str(os.getpid())],
                                 stdout=subprocess.DEVNULL,stderr=log)
        values={}
        try:
            deadline=time.monotonic()+12
            while time.monotonic()<deadline:
                try:p=ui.recv(256).decode().split()
                except socket.timeout:continue
                if p[1]=='S':values.setdefault(int(p[2]),set()).add(round(float(p[3]),1))
                elif p[1]=='P':values.setdefault(0,set()).add(round(float(p[2]),1))
        finally:
            process.terminate();process.wait(timeout=4);done.set();thread.join(2);server.close();ui.close()
            log.seek(0);text=log.read().decode(errors='replace');log.close()
        if errors:raise errors[0]
        self.assertIn('profile=D73N57B0',text)
        self.assertEqual(requests.count('1a80'),2,'the session was dropped\n'+text)  # route and identification
        self.assertEqual({k:values.get(k) for k in (0,1,2,4)},{0:{1800.0},1:{85.0},2:{80.0},4:{1000.0}},text)
        sizes=[(len(q)-4)//4 for q in requests if q[:4]=='2c10']
        self.assertEqual(sum(n>8 for n in sizes),1,'one refusal is enough\n'+text)
        self.assertIn('values per request limited to 4',text)

if __name__=='__main__':unittest.main()
