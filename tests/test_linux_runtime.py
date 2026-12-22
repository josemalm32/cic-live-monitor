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

@unittest.skipUnless(sys.platform.startswith('linux'),'POSIX process/socket integration runs on Linux')
class RuntimeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp=tempfile.TemporaryDirectory(prefix='n57-integration-')
        cls.out=Path(cls.temp.name)
        subprocess.run(['gcc','-std=gnu99','-D_POSIX_C_SOURCE=200809L','-I'+str(ROOT/'include'),
                        *[str(ROOT/'src'/s) for s in ('core.c','control.c','ipc.c','profile.c','transport.c','moip.c','storage.c','collector.c')],
                        '-lm','-o',str(cls.out/'n57-collect')],check=True)
        sdk=Path(os.environ.get('CFW_SDK_DIR','/cfw'))
        subprocess.run(['gcc','-std=gnu99','-D_POSIX_C_SOURCE=200809L','-I'+str(ROOT/'include'),
                        '-I'+str(sdk/'include'),*[str(ROOT/'src'/s) for s in ('core.c','ipc.c','module.c')],
                        str(ROOT/'tests/supervisor_driver.c'),'-lm','-lpthread','-o',str(cls.out/'supervisor')],check=True)

    @classmethod
    def tearDownClass(cls):cls.temp.cleanup()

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
        sources=[ROOT/'src'/s for s in ('core.c','control.c','ipc.c','storage.c','ui.c','renderer.c')]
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

    def test_identification_mode_never_reads_dtc(self):
        from test_jobs import receive,frame
        session=self.out/'identify';session.mkdir()
        data=self.out/'data';data.mkdir(exist_ok=True)
        (data/'n57-d73-ident.profile').write_text((ROOT/'profiles/n57-d73-ident.profile').read_text())
        ui=socket.socket(socket.AF_UNIX,socket.SOCK_DGRAM);ui.bind(str(session/'ui'));ui.settimeout(3)
        requests=[];done=threading.Event()
        server=socket.socket();server.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1)
        server.bind(('127.0.0.1',6801));server.listen(4);server.settimeout(.1)
        def responder():
            while not done.is_set():
                try:c,_=server.accept()
                except socket.timeout:continue
                with c:
                    requests.append(receive(c))
                    c.sendall(frame(1,bytes.fromhex('f0f471010f0b12000662f150010203')))
        thread=threading.Thread(target=responder,daemon=True);thread.start()
        process=subprocess.Popen([str(self.out/'n57-collect'),str(session),str(data),str(data),'--identify',str(os.getpid())],stdout=subprocess.DEVNULL)
        try:
            deadline=time.monotonic()+3
            while not requests and time.monotonic()<deadline:
                try:ui.recv(192)
                except socket.timeout:pass
            self.assertTrue(requests,'identification query was not sent')
            for _ in range(3):ui.sendto(b'N57/1 C 1 DTC',str(session/'ctl'));time.sleep(.1)
            self.assertEqual(requests,[(1,bytes.fromhex('f4f031010f0b12000322f150'))])
        finally:
            process.terminate();process.wait(timeout=4);done.set();thread.join(2);server.close();ui.close()

    def test_real_jobs_reidentify_and_prepare_after_disconnect(self):
        from test_jobs import PROFILE,receive,frame
        session=self.out/'real-jobs';session.mkdir();data=self.out/'real-data';data.mkdir()
        (data/'dde.profile').write_text(PROFILE)
        ui=socket.socket(socket.AF_UNIX,socket.SOCK_DGRAM);ui.bind(str(session/'ui'));ui.settimeout(.2)
        requests=[];errors=[];done=threading.Event()
        server=socket.socket();server.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1)
        server.bind(('127.0.0.1',6801));server.listen(4);server.settimeout(.2)
        def responder():
            try:
                for connection in range(2):
                    while not done.is_set():
                        try:c,_=server.accept();break
                        except socket.timeout:continue
                    else:return
                    with c:
                        c.settimeout(.2);sequence=[]
                        while not done.is_set():
                            try:kind,body=receive(c)
                            except socket.timeout:continue
                            except EOFError:break
                            self.assertEqual(kind,1);self.assertEqual(body[:7],bytes.fromhex('f4f031010f0b12'))
                            self.assertEqual(struct.unpack('>H',body[7:9])[0],len(body)-9)
                            q=body[9:].hex();sequence.append(q);requests.append((connection,q))
                            answers={'22f150':'62f150010203','2c03f303':'6c03f303',
                                     '2c01f3031234010212350102':'6c01f303','22f303':'62f303177004b0',
                                     '19020c':'5902ff1234560c'}
                            self.assertIn(q,answers)
                            answer=bytes.fromhex(answers[q])
                            c.sendall(frame(1,bytes.fromhex('f0f471010f0b12')+struct.pack('>H',len(answer))+answer))
                            if connection==0 and q=='22f303':break
                        self.assertEqual(sequence[:4],['22f150','2c03f303','2c01f3031234010212350102','22f303'])
            except Exception as e:errors.append(e)
        thread=threading.Thread(target=responder,daemon=True);thread.start()
        process=subprocess.Popen([str(self.out/'n57-collect'),str(session),str(data),str(data),'--real',str(os.getpid())],stdout=subprocess.DEVNULL)
        try:
            deadline=time.monotonic()+14;seen=False
            while time.monotonic()<deadline:
                try:packet=ui.recv(192)
                except socket.timeout:continue
                if (1,'22f303') in requests:
                    ui.sendto(b'N57/1 C 1 DTC',str(session/'ctl'))
                if b'DTC 123456 / estado 0C' in packet:seen=True;break
            self.assertTrue(seen,requests)
            self.assertEqual(sum(q=='22f150' for _,q in requests),2)
            self.assertEqual(sum(q=='19020c' for _,q in requests),1)
        finally:
            process.terminate();process.wait(timeout=4);done.set();thread.join(2);server.close();ui.close()
        if errors:raise errors[0]

    def test_refused_reads_use_the_dynamic_block_or_are_disabled(self):
        """F10 diesel, 2026-12-22: only 06/FA answers and every direct 22 <did> gets NRC 31."""
        session=self.out/'refused';session.mkdir();data=self.out/'refused-data';data.mkdir()
        ui=socket.socket(socket.AF_UNIX,socket.SOCK_DGRAM);ui.bind(str(session/'ui'));ui.settimeout(.2)
        requests=[];errors=[];done=threading.Event()
        server=socket.socket();server.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1)
        server.bind(('127.0.0.1',10200));server.listen(4);server.settimeout(.2)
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
        self.assertGreater(requests.count('2c01f30345170102'),1,text)  # then always through F303
        self.assertEqual(requests.count('2c01f30342320102'),2,text)    # pedal: disabled after two refusals
        self.assertIn('disabled',text)
        self.assertEqual(requests.count('22f150'),1,'the session was dropped\n'+text)

if __name__=='__main__':unittest.main()
