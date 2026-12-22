"""Real native client, synthetic HSFZ server. No car connection."""
from pathlib import Path
import os,socket,struct,subprocess,threading,time,unittest
ROOT=Path(__file__).resolve().parents[1]
def frame(kind,body):return struct.pack('>IH',len(body),kind)+body
def receive(s):
    def exact(n):
        b=b''
        while len(b)<n:
            chunk=s.recv(n-len(b))
            if not chunk:raise EOFError()
            b+=chunk
        return b
    n,k=struct.unpack('>IH',exact(6))
    return k,exact(n)

PROFILE='''N57PROFILE 2
name synthetic
target 12
tester f4
verified 1
evidence synthetic-fixture-only
identity 62f150010203
provenance aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa
reference bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb
job 0 STATUS_FIXTURE 22f303 62f303
step 0 2c03f303 6c03f303
step 0 2c01f3031234010212350102 6c01f303
value 0 0 3 2 0 0 0.5 0
value 1 0 5 2 0 0 0.1 -40
dtc 19020c 5902
'''
class JobTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.exe=ROOT/'out/host/diag-driver.exe';cls.exe.parent.mkdir(parents=True,exist_ok=True)
        cmd=['gcc','-std=c99','-Wall','-Wextra','-Werror','-Iinclude','src/core.c','src/profile.c',
             'src/transport.c','tests/diag_driver.c','-lm','-o',str(cls.exe)]
        if os.name=='nt':cmd+=['-lws2_32']
        subprocess.run(cmd,cwd=ROOT,check=True)
    def run_server(self,handler,argument='twice'):
        errors=[]
        with socket.socket() as server:
            server.bind(('127.0.0.1',0));server.listen(1);server.settimeout(4)
            def work():
                try:
                    with server.accept()[0] as s:s.settimeout(4);handler(s)
                except Exception as e:errors.append(e)
            t=threading.Thread(target=work);t.start()
            r=subprocess.run([str(self.exe),str(server.getsockname()[1]),str(argument)],cwd=ROOT,capture_output=True,text=True,timeout=8)
            t.join(5)
            if errors:raise errors[0]
            return r
    def profile(self,text=PROFILE):
        p=ROOT/'out/host/job.profile';p.write_text(text);return p
    def test_persistent_session_and_alive(self):
        def server(s):
            for _ in range(2):
                self.assertEqual(receive(s),(1,bytes.fromhex('f41222f150')))
                s.sendall(frame(0x12,b''))
                self.assertEqual(receive(s),(0x13,bytes.fromhex('00f4')))
                s.sendall(frame(2,bytes.fromhex('f41222f150'))+frame(1,bytes.fromhex('12f462f150010203')))
        r=self.run_server(server);self.assertEqual(r.returncode,0,r.stdout+r.stderr)
    def test_job_sequence_and_two_values(self):
        def server(s):
            for req,res in [('2c03f303','6c03f303'),('2c01f3031234010212350102','6c01f303'),('22f303','62f303177004b0')]:
                self.assertEqual(receive(s),(1,bytes.fromhex('f412'+req)))
                s.sendall(frame(1,bytes.fromhex('12f4'+res)))
        r=self.run_server(server,self.profile())
        self.assertEqual(r.returncode,0,r.stdout+r.stderr)
        self.assertIn('value 0 3000',r.stdout);self.assertIn('value 1 80',r.stdout)
    def test_failed_preparation_does_not_read(self):
        def server(s):
            self.assertEqual(receive(s),(1,bytes.fromhex('f4122c03f303')))
            s.sendall(frame(1,bytes.fromhex('12f47f2c22')))  # NRC 31 here only means nothing to clear
            self.assertEqual(s.recv(1),b'')
        self.assertEqual(self.run_server(server,self.profile()).returncode,1)
    def test_invalid_profiles_rejected_before_connection(self):
        for before,after in [('2c03f303','2e03f303'),('2c01f3031234010212350102','2c01f30312340002'),
                             ('6c01f303','6c01f304'),('value 1 0','value 0 0'),('provenance a','provenance z'),
                             ('step 0 2c03f303 6c03f303\n',''),('dtc 19020c 5902','dtc 14020c 5402')]:
            r=subprocess.run([str(self.exe),'validate',str(self.profile(PROFILE.replace(before,after)))],cwd=ROOT,capture_output=True,text=True)
            self.assertEqual(r.returncode,3,r.stdout)
    def test_kwp_local_block_requires_matching_steps(self):
        head=PROFILE.split('job 0')[0].replace('PROFILE 2','PROFILE 3').replace('62f150010203','5a8001020304')
        body='job 0 RPM 21F0 61F0\nstep 0 2CF004 6CF004\nstep 0 2CF0020102580001 6CF00201\nvalue 0 0 2 2 0 0 1 0\n'
        for sample in [body,body.replace('step 0 2CF004 6CF004\n',''),
                       body.replace('010258','010158'),body.replace('21F0','21FF'),
                       body.replace('2CF004','2CF005'),body.replace('21F0 61F0','224000 624000')]:
            result=subprocess.run([str(self.exe),'validate',str(self.profile(head+sample))],cwd=ROOT,capture_output=True)
            self.assertEqual(result.returncode,0 if sample==body else 3)

    def kwp_block(self,*answers):
        text=(PROFILE.split('job 0')[0].replace('PROFILE 2','PROFILE 3').replace('62f150010203','5a8001020304')+
              'job 0 RPM 21F0 61F0\nstep 0 2CF004 6CF004\nstep 0 2CF0020102480701 6CF00201\nvalue 0 0 2 2 0 0 0.25 0\n')
        seen=[]
        def server(s):
            for answer in answers:
                seen.append(receive(s)[1][2:].hex());s.sendall(frame(1,bytes.fromhex('12f4'+answer)))
        return self.run_server(server,self.profile(text)),seen
    def test_kwp_local_block_accepts_iso_and_echoed_replies(self):
        # ISO 14230-3 answers 6C <local id>; some units may also echo the mode.
        for define in [('6cf0','6cf0'),('6cf004','6cf00201'),('7f2c31','6cf0')]:  # last: nothing to clear yet
            r,seen=self.kwp_block(*define,'61f00c80')
            self.assertEqual(r.returncode,0,r.stdout+r.stderr)
            self.assertIn('value 0 800',r.stdout)
            self.assertEqual(seen,['2cf004','2cf0020102480701','21f0'])
    def test_kwp_local_block_rejects_other_id_and_negative_reply(self):
        self.assertEqual(self.kwp_block('6cf1')[0].returncode,3)
        self.assertEqual(self.kwp_block('7f2c22')[0].returncode,1)
        self.assertEqual(self.kwp_block('6cf0','7f2c31')[0].returncode,1)

    def test_nack_is_gateway_failure(self):
        def server(s):
            receive(s);s.sendall(frame(0xff,b''))
        self.assertEqual(self.run_server(server).returncode,4)
    def test_pending_extends_response_deadline(self):
        def server(s):
            for i in range(2):
                receive(s)
                if i==0:
                    s.sendall(frame(1,bytes.fromhex('12f47f2278')));time.sleep(2.1)
                s.sendall(frame(1,bytes.fromhex('12f462f150010203')))
        self.assertEqual(self.run_server(server).returncode,0)
    def test_dynamic_read_without_definition_rejected(self):
        text=PROFILE.replace('step 0 2c03f303 6c03f303\n','').replace('step 0 2c01f3031234010212350102 6c01f303\n','')
        r=subprocess.run([str(self.exe),'validate',str(self.profile(text))],cwd=ROOT,capture_output=True,text=True)
        self.assertEqual(r.returncode,3,r.stdout)
    def test_rpm_torque_share_response_and_produce_power(self):
        text=PROFILE.replace('value 1 0 5 2 0 0 0.1 -40','value 5 0 5 2 0 0 0.1 0')
        def server(s):
            for answer in ['6c03f303','6c01f303','62f30317701388']:
                receive(s);s.sendall(frame(1,bytes.fromhex('12f4'+answer)))
        r=self.run_server(server,self.profile(text))
        self.assertEqual(r.returncode,0,r.stdout+r.stderr)
        self.assertIn('value 0 3000',r.stdout);self.assertIn('value 5 500',r.stdout)
        self.assertIn('power 157.079',r.stdout)
    def test_regeneration_bit_not_other_status_bits(self):
        text=PROFILE[:PROFILE.index('job 0')]+'''job 0 STATUS_FIXTURE 221234 621234
bit 17 0 3 4 00000002
'''
        path=self.profile(text)
        for raw in [0,1,2,3,4,0x80000000,0xffffffff,0xfffffffd]:
            r=subprocess.run([str(self.exe),'decode',str(path),'0','621234'+raw.to_bytes(4,'big').hex()],cwd=ROOT,capture_output=True,text=True)
            self.assertEqual(r.returncode,0,r.stdout)
            self.assertEqual(r.stdout.strip(),f'value 17 {int(bool(raw&2))}')
        r=subprocess.run([str(self.exe),'decode',str(path),'0','621234000002'],cwd=ROOT,capture_output=True,text=True)
        self.assertEqual(r.stdout.strip(),'reject 17')
        for bad in ['00000000','00000003','100000000']:
            p=self.profile(text.replace('00000002',bad))
            r=subprocess.run([str(self.exe),'validate',str(p)],cwd=ROOT,capture_output=True,text=True)
            self.assertEqual(r.returncode,3,r.stdout)

if __name__=='__main__':unittest.main()
