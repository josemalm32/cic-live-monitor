"""Independent build: public CFW headers only; no deploy and no BMW libraries."""
import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import shutil
import struct
import subprocess
import sys
import time
import zipfile
import zlib

ROOT=Path(__file__).resolve().parents[1]
LOCK=json.loads((ROOT/'dependencies.lock.json').read_text())

def sha(path):return hashlib.sha256(Path(path).read_bytes()).hexdigest()

def sdk_check(sdk,dev=False,platform=None):
    sdk=Path(sdk).resolve()
    if not (sdk/'lvgl-sdk.json').is_file():sdk=sdk/'out/sdk'
    manifest=json.loads((sdk/'lvgl-sdk.json').read_text())
    for name,digest in manifest['files'].items():
        rel=PurePosixPath(name);path=sdk.joinpath(*rel.parts)
        if rel.is_absolute() or '..' in rel.parts or not path.resolve().is_relative_to(sdk):
            raise ValueError('Unsafe SDK path')
        if not path.is_file() or sha(path)!=digest:raise ValueError('SDK hash mismatch: '+name)
    actual={p.relative_to(sdk).as_posix() for base in ('include','lib')
            for p in (sdk/base).rglob('*') if p.is_file()}
    if set(manifest['files'])!=actual:raise ValueError('SDK inventory mismatch')
    required=('include/cicfw/module.h','include/cicfw/gfx.h','include/cicfw/lvgl.h',
              'include/cicfw/lvgl_config.h','include/lvgl/lvgl.h','include/lv_conf.h')
    if any(p not in manifest['files'] for p in required):raise ValueError('Incomplete CFW LVGL SDK')
    if not dev and (manifest['revision']!=LOCK['cfw']['revision'] or manifest['dirty_headers']):
        raise ValueError('CFW SDK revision/headers differ from lock; --dev for development only')
    if manifest['contract']!=LOCK['lvgl']['contract'] or manifest['soname']!=LOCK['lvgl']['soname']:
        raise ValueError('CFW LVGL contract mismatch')
    headers={p:h for p,h in manifest['files'].items() if p.startswith('include/')}
    fingerprint=hashlib.sha256(json.dumps(headers,sort_keys=True).encode()).hexdigest()
    if not dev and fingerprint!=LOCK['lvgl']['headers_sha256']:raise ValueError('Unpinned SDK headers')
    if platform:
        library='lib/'+platform+'/'+('cicfw-lvgl8.dll' if platform=='windows' else manifest['soname'])
        if library not in manifest['files']:raise ValueError('SDK library missing: '+library)
        if platform=='windows' and 'lib/windows/libcicfw-lvgl8.dll.a' not in manifest['files']:
            raise ValueError('SDK Windows import library missing')
    return sdk,{'revision':manifest['revision'],'dirty_headers':manifest['dirty_headers'],
                'lvgl_contract':manifest['contract'],
                'headers':{p:sha(sdk/p) for p in required}}


class Compiler:
    def __init__(self,sh4=False):
        self.sh4=sh4;self.env=os.environ.copy()
        if sh4:
            host=Path(self.env.get('QNX_HOST','C:/QNX630/host/win32/x86'))
            target=Path(self.env.get('QNX_TARGET','C:/QNX630/target/qnx6'))
            self.env.update(QNX_HOST=str(host),QNX_TARGET=str(target))
            self.env['PATH']=str(host/'usr/bin')+os.pathsep+self.env.get('PATH','')
            self.bin=host/'usr/bin';self.cc=str(self.bin/('ntosh-gcc-3.3.5.exe' if os.name=='nt' else 'ntosh-gcc-3.3.5'))
        else:self.cc='gcc'
        self.out=ROOT/'out'/('sh4' if sh4 else 'host');self.out.mkdir(parents=True,exist_ok=True)
        self.logs=[]
        self.headers=hashlib.sha256(b''.join(p.read_bytes() for p in sorted((ROOT/'include').rglob('*.h')))).digest()
    def run(self,args):
        for attempt in range(10):
            try:
                result=subprocess.run([str(x) for x in args],cwd=ROOT,env=self.env,capture_output=True,text=True,timeout=45)
            except subprocess.TimeoutExpired as error:
                self.logs.append('Toolchain process timed out after 45 seconds: '+str(args[0])+'\n')
                if self.sh4 and attempt<2:continue
                (self.out/'compile.log').write_text(''.join(self.logs),encoding='utf-8')
                raise RuntimeError('Toolchain process timed out: '+str(args[0])) from error
            except OSError as error:
                if self.sh4 and getattr(error,'winerror',None)==623 and attempt<9:
                    time.sleep(.3);continue
                raise
            self.logs.append(result.stdout+result.stderr)
            if not result.returncode:return result.stdout
            if not self.sh4 or not any(s in result.stderr for s in ('fork','heap allocated','died')):break
            time.sleep(.3)
        (self.out/'compile.log').write_text(''.join(self.logs),encoding='utf-8')
        raise RuntimeError(' '.join(str(x) for x in args)+'\n'+result.stdout+result.stderr)
    def compile(self,source,flags):
        source=Path(source).resolve()
        shown=Path(os.path.relpath(source,ROOT)).as_posix() # __FILE__ ends up in the binary
        if self.sh4:flags=['-m4','-ml','-D_QNX_SOURCE',*['-W' if f=='-Wextra' else f for f in flags]]
        headers=b'' if any(f.startswith('-DN57_LVGL_TREE=') for f in flags) else self.headers
        if source.name in ('bmw.c','ui.c'):headers+=(ROOT/'src/text.h').read_bytes()
        if source.name=='module.c':headers+=(ROOT/'src/language.h').read_bytes()
        if source.name=='collector.c':
            headers+=(ROOT/'src/freeze.h').read_bytes()+(ROOT/'src/engine.h').read_bytes()
            headers+=(ROOT/'profiles/ef.inc').read_bytes()
            table=ROOT/'private/diagnosis/dtc.h'
            if table.exists():headers+=table.read_bytes()
        key=hashlib.sha256((shown+'\0'+' '.join(flags)).encode()+source.read_bytes()+headers).hexdigest()[:20]
        obj=self.out/(source.stem+'-'+key+'.o')
        if not obj.exists():self.run([self.cc,*flags,'-c',shown,'-o',obj])
        return obj
    def link(self,name,objs,flags=()):
        binary=self.out/name
        self.run([self.cc,*(['-m4','-ml'] if self.sh4 else []),
                  *[p.relative_to(ROOT).as_posix() for p in objs],*flags,'-o',binary])
        if self.sh4:
            tool=self.bin/('ntosh-strip.exe' if os.name=='nt' else 'ntosh-strip')
            self.run([tool,binary])
        (self.out/'compile.log').write_text(''.join(self.logs),encoding='utf-8')
        return binary

def png_from_ppm(path):
    data=path.read_bytes();magic,dim,maxv,rgb=data.split(b'\n',3);w,h=map(int,dim.split())
    assert magic==b'P6' and maxv==b'255' and len(rgb)==w*h*3
    def chunk(tag,body):return struct.pack('>I',len(body))+tag+body+struct.pack('>I',zlib.crc32(tag+body)&0xffffffff)
    raw=b''.join(b'\0'+rgb[y*w*3:(y+1)*w*3] for y in range(h))
    path.with_suffix('.png').write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',w,h,8,2,0,0,0))+
                                        chunk(b'IDAT',zlib.compress(raw))+chunk(b'IEND',b''))

def build_ui(c,sdk):
    flags=['-std=gnu99','-Os','-fPIC','-Wall','-Wextra','-DLV_CONF_INCLUDE_SIMPLE','-Iinclude',
           '-I'+str(sdk/'include'),'-I'+str(sdk/'include/lvgl')]
    flags+=['-DN57_LV_CONFIG=0x'+sha(sdk/'include/lv_conf.h')[:8]]
    ui_flags=flags+(['-DN57_PRODUCTION'] if c.sh4 else [])
    return [c.compile(ROOT/'src/ui.c',ui_flags)],flags


def lvgl_link(c,sdk):
    platform='windows' if os.name=='nt' else 'linux'
    directory=sdk/'lib'/platform
    if platform=='windows':
        shutil.copyfile(directory/'cicfw-lvgl8.dll',c.out/'cicfw-lvgl8.dll')
        return [str(directory/'libcicfw-lvgl8.dll.a')]
    return [str(directory/LOCK['lvgl']['soname']),
            '-Wl,-rpath,'+str(directory)]


def check_elf(path,shared=False):
    data=path.read_bytes()
    if data[:6]!=b'\x7fELF\x01\x01' or struct.unpack_from('<H',data,18)[0]!=42:
        raise ValueError('Expected SH4 ELF32 little-endian: '+str(path))
    if struct.unpack_from('<H',data,16)[0]!=(3 if shared else 2):raise ValueError('Wrong ELF type')

def static_sources(src):
    files={f.relative_to(src).as_posix():sha(f) for f in src.rglob('*') if f.is_file()}
    digest=hashlib.sha256(json.dumps(files,sort_keys=True).encode()).hexdigest()
    if digest!=LOCK['lvgl']['source_sha256']:
        raise ValueError('Expected pinned LVGL source tree (src, lvgl.h, lv_conf_template.h and LICENCE.txt)')
    return sorted((src/'src').rglob('*.c'))

def package(binaries,sdk,sdk_info,private_profile=None,dev=False):
    target=ROOT/'out'/('private-release' if private_profile else 'release')/'plugins/n57-monitor'
    target.mkdir(parents=True,exist_ok=True)
    sources={'plugin.ini':ROOT/'packaging/plugin.ini','dependencies.lock.json':ROOT/'dependencies.lock.json',
             'LVGL-LICENCE.txt':sdk/'LVGL-LICENCE.txt'}
    from verify_package import profile_files
    sources.update(profile_files())
    if private_profile:
        sources['dde.profile']=private_profile
    expected=set(binaries)|set(sources)
    if {p.name for p in target.iterdir()}-expected:raise ValueError('Unexpected stale package files')
    for name,path in binaries.items():check_elf(path,name.endswith('.so'));shutil.copyfile(path,target/name)
    for name,source in sources.items():shutil.copyfile(source,target/name)
    fields = dict(line.split('=', 1) for line in (target/'plugin.ini').read_text().splitlines() if '=' in line)
    version = fields['version']
    if f'#define N57_VERSION "{version}"' not in (ROOT/'include/n57/core.h').read_text():
        raise ValueError('N57_VERSION differs from plugin.ini')
    receipt={'app':'BMW CIC Live Monitor','version':version,'menu':fields['menu'],'state':'BUILD_ONLY_NOT_VEHICLE_VALIDATED',
             'private_profile':bool(private_profile),'lvgl_link':'static',
             'diagnosis_transport':'PROFILE_GATED_READ_ONLY',
             'cfw':sdk_info,'cfw_sdk':'unpinned-development' if dev else 'pinned','dependencies':LOCK,'files':{p.name:{'bytes':p.stat().st_size,'sha256':sha(p)} for p in sorted(target.iterdir())}}
    (ROOT/'out/receipt.json').write_text(json.dumps(receipt,indent=2)+'\n')
    suffix='private' if private_profile else 'cfw'
    package_path=ROOT/f'out/bmw-cic-live-monitor-{version}-{suffix}.zip'
    candidate=package_path.with_suffix('.tmp')
    with zipfile.ZipFile(candidate,'w',zipfile.ZIP_DEFLATED) as z:
        for p in sorted(target.iterdir()):
            info=zipfile.ZipInfo('plugins/n57-monitor/'+p.name,(1980,1,1,0,0,0));info.create_system=3
            info.external_attr=(0o100755 if p.name in binaries else 0o100644)<<16
            z.writestr(info,p.read_bytes(),compress_type=zipfile.ZIP_DEFLATED)
        z.write(ROOT/'out/receipt.json','receipt.json')
    from verify_package import verify_package
    verify_package(candidate)
    candidate.replace(package_path)
    print('Package:',package_path)

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--host-test',action='store_true')
    p.add_argument('--sh4',action='store_true');p.add_argument('--dev',action='store_true')
    p.add_argument('--sdk',default=os.environ.get('CFW_SDK_DIR'))
    p.add_argument('--static-lvgl',type=Path,help='Pinned LVGL 8.3.11 sources for the SH4 renderer')
    p.add_argument('--private-profile',type=Path,help='Include a verified DDE profile in a private ZIP')
    args=p.parse_args()
    if args.host_test==args.sh4:p.error('Choose exactly one build target')
    if args.private_profile:
        if not args.sh4 or args.dev:p.error('Private packages require the pinned SH4 build')
        from verify_package import check_profile
        check_profile(args.private_profile.read_bytes())
    if not args.sdk:p.error('Set CFW_SDK_DIR or --sdk')
    sdk,sdk_info=sdk_check(args.sdk,args.dev,None if args.sh4 else ('windows' if os.name=='nt' else 'linux'))
    c=Compiler(args.sh4);objs,flags=build_ui(c,sdk);lvgl=[] if args.sh4 else lvgl_link(c,sdk)
    common=['-std=gnu99','-Os','-Wall','-Wextra','-fPIC','-Iinclude','-I'+str(sdk/'include'),
            '-DN57_CFW_HEADERS=0x'+hashlib.sha256(json.dumps(sdk_info['headers'],sort_keys=True).encode()).hexdigest()[:8]]
    if args.sh4:common.append('-DN57_PRODUCTION')
    core=c.compile(ROOT/'src/core.c',common)
    if args.host_test and not args.sh4:
        test=c.compile(ROOT/'tests/test_ui.c',flags);profile=c.compile(ROOT/'src/profile.c',common)
        binary=c.link('test_ui.exe' if os.name=='nt' else 'test_ui',[*objs,core,profile,test],[*lvgl,'-lm'])
        (ROOT/'out/preview').mkdir(parents=True,exist_ok=True)
        for w in ('1280','800'):subprocess.run([str(binary),w],cwd=ROOT,check=True)
        for ppm in (ROOT/'out/preview').glob('*.ppm'):png_from_ppm(ppm)
    elif args.sh4:
        if args.private_profile and not (ROOT/'private/diagnosis/dtc.h').is_file():
            raise ValueError('Generate the local DTC table first')
        ipc=c.compile(ROOT/'src/ipc.c',common)
        if args.private_profile:common.append('-DN57_DTC_TABLE')
        profile=c.compile(ROOT/'src/profile.c',common);transport=c.compile(ROOT/'src/transport.c',common);diag=[*common,'-Ithird_party/cfw-diag'];shared=[c.compile(ROOT/f,diag) for f in ('src/shared.c','third_party/cfw-diag/client.c','third_party/cfw-diag/moip.c')]
        storage=c.compile(ROOT/'src/storage.c',common)
        control=c.compile(ROOT/'src/control.c',common)
        client=c.compile(ROOT/'src/client.c',common)
        runtime=c.compile(ROOT/'src/renderer.c',[*flags,*common])
        src=(args.static_lvgl or sdk.parent/'deps/lvgl').resolve()
        sources=static_sources(src)
        print('static LVGL:',len(sources),'sources',flush=True)
        lflags=['-std=gnu99','-O2','-DLV_CONF_INCLUDE_SIMPLE','-I'+str(sdk/'include'),'-I'+str(src),
                '-DN57_LVGL_TREE=0x'+LOCK['lvgl']['source_sha256'][:8],
                '-DN57_LV_CONFIG=0x'+sha(sdk/'include/lv_conf.h')[:8]]
        render_objs=[*objs,core,control,client,ipc,storage,runtime]+[c.compile(f,lflags) for f in sources]
        render_libs=['-lm','-lsocket']
        binaries={'n57-render':c.link('n57-render',render_objs,render_libs),
                  'n57-restore':c.link('n57-restore',[c.compile(ROOT/'src/restore.c',common)]),
                  'n57-collect':c.link('n57-collect',[core,control,ipc,storage,profile,transport,*shared,c.compile(ROOT/'src/collector.c',common)],['-lm','-lsocket']),
                  }
        module=c.compile(ROOT/'src/module.c',[*common,'-fPIC'])
        binaries['n57_monitor.so']=c.link('n57_monitor.so',[module,c.compile(ROOT/'src/bmw.c',common),client,control,storage,ipc,core],['-shared','-Wl,-z,defs','-lsocket','-lm'])
        from verify_package import verify_renderer_link
        verify_renderer_link(binaries['n57-render'].read_bytes(),LOCK['lvgl']['soname'])
        # The LVGL contract is always enforced; --dev only accepts a CFW revision other than the lock.
        package(binaries,sdk,sdk_info,args.private_profile,args.dev)
    else:p.error('Choose --host-test or --sh4')

if __name__=='__main__':main()
