"""Build app.so with a free SH4 GCC and package it in out/. Never deploys.

  python tools/build.py               package for the car
  python tools/build.py --host-test   draw every page on this computer (out/preview)

CFW SDK 0.12.0 or later: --sdk or CFW_SDK, default ../cic-plugin-framework/out/sdk. Its docs/apps.md tells how to
get the compiler.
"""
import argparse
import hashlib
import importlib.util
import json
import os
from pathlib import Path, PurePosixPath
import shutil
import struct
import subprocess
import sys
import zipfile
import zlib

ROOT=Path(__file__).resolve().parents[1]
LOCK=json.loads((ROOT/'dependencies.lock.json').read_text())
sys.path.insert(0,str(ROOT/'tools'))
SOURCES=['main','link','car','collector','storage','profile','transport','control','client','bmw','core','place','screens','ui']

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
    required=('include/cicfw/app.h','include/cicfw/gfx.h','include/cicfw/lvgl.h',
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


def load_cfw(sdk):
    spec=importlib.util.spec_from_file_location('cfw',sdk/'cfw.py')
    cfw=importlib.util.module_from_spec(spec);spec.loader.exec_module(cfw)
    return cfw

def app_flags(cfw,cc,sdk,private=False):
    """Compiler arguments: the C library and the services are only the ones CFW gives to apps."""
    return [*cfw.APP_CFLAGS,'-DN57_PRODUCTION',*(['-DN57_DTC_TABLE'] if private else []),'-I'+cc.path(ROOT/'include'),
            '-isystem',cc.path(sdk/'include-app/libc'),'-isystem',cc.run(['-print-file-name=include']).strip(),
            '-isystem',cc.path(sdk/'include')]

def compile_app(sdk,private_table=None):
    cfw=load_cfw(sdk);out=ROOT/'out/sh4';out.mkdir(parents=True,exist_ok=True)
    cc=cfw.FreeCompiler([ROOT,sdk])
    so,script=out/'app.so',out/'app.map'
    script.write_text('{ global: cfw_app_query; local: *; };\n',encoding='ascii',newline='\n')
    cc.run([*app_flags(cfw,cc,sdk,bool(private_table)),*cfw.APP_LDFLAGS,'-Wl,--version-script,'+cc.path(script),
            *[cc.path(ROOT/'src'/(s+'.c')) for s in SOURCES],'-lgcc','-o',cc.path(so)])
    cfw.check_app(sdk,so)
    return so

def png_from_ppm(path):
    data=path.read_bytes();magic,dim,maxv,rgb=data.split(b'\n',3);w,h=map(int,dim.split())
    assert magic==b'P6' and maxv==b'255' and len(rgb)==w*h*3
    def chunk(tag,body):return struct.pack('>I',len(body))+tag+body+struct.pack('>I',zlib.crc32(tag+body)&0xffffffff)
    raw=b''.join(b'\0'+rgb[y*w*3:(y+1)*w*3] for y in range(h))
    path.with_suffix('.png').write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',w,h,8,2,0,0,0))+
                                        chunk(b'IDAT',zlib.compress(raw))+chunk(b'IEND',b''))

def lvgl_link(out,sdk):
    platform='windows' if os.name=='nt' else 'linux'
    directory=sdk/'lib'/platform
    if platform=='windows':
        shutil.copyfile(directory/'cicfw-lvgl8.dll',out/'cicfw-lvgl8.dll')
        return [str(directory/'libcicfw-lvgl8.dll.a')]
    return [str(directory/LOCK['lvgl']['soname']),
            '-Wl,-rpath,'+str(directory)]


def host_test(sdk):
    out=ROOT/'out/host';out.mkdir(parents=True,exist_ok=True)
    binary=out/('test_ui.exe' if os.name=='nt' else 'test_ui')
    subprocess.run(['gcc','-std=gnu99','-Os','-Wall','-Wextra','-DLV_CONF_INCLUDE_SIMPLE','-Iinclude','-isystem',str(sdk/'include'),
                    'src/ui.c','src/core.c','src/screens.c','src/profile.c','tests/test_ui.c','tests/fake_cfw.c',
                    *lvgl_link(out,sdk),'-lm',*([] if os.name=='nt' else ['-lpthread']),'-o',str(binary)],cwd=ROOT,check=True)
    (ROOT/'out/preview').mkdir(parents=True,exist_ok=True)
    runs=[subprocess.Popen([str(binary),w],cwd=ROOT) for w in ('1280','800')]
    if any([r.wait() for r in runs]):raise RuntimeError('UI test failed')
    for ppm in (ROOT/'out/preview').glob('*.ppm'):png_from_ppm(ppm)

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
    for name,path in binaries.items():shutil.copyfile(path,target/name)
    for name,source in sources.items():shutil.copyfile(source,target/name)
    fields = dict(line.split('=', 1) for line in (target/'plugin.ini').read_text().splitlines() if '=' in line)
    version = fields['version']
    if f'#define N57_VERSION "{version}"' not in (ROOT/'include/n57/core.h').read_text():
        raise ValueError('N57_VERSION differs from plugin.ini')
    receipt={'app':'BMW CIC Live Monitor','version':version,'menu':fields['menu'],'state':'BUILD_ONLY_NOT_VEHICLE_VALIDATED',
             'private_profile':bool(private_profile),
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
    p=argparse.ArgumentParser(description=__doc__,formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--host-test',action='store_true',help='Test and draw the pages on this computer')
    p.add_argument('--dev',action='store_true',help='Accept a CFW SDK other than the pinned one')
    p.add_argument('--sdk',default=os.environ.get('CFW_SDK',ROOT.parent/'cic-plugin-framework/out/sdk'))
    p.add_argument('--private-profile',type=Path,help='Include a verified DDE profile in a private ZIP')
    args=p.parse_args()
    if args.private_profile:
        if args.host_test or args.dev:p.error('Private packages require the pinned SDK')
        from verify_package import check_profile
        check_profile(args.private_profile.read_bytes())
    table=ROOT/'private/diagnosis/dtc.h'
    if args.private_profile and not table.is_file():raise ValueError('Generate the local DTC table first')
    sdk,info=sdk_check(args.sdk,args.dev,('windows' if os.name=='nt' else 'linux') if args.host_test else None)
    if args.host_test:host_test(sdk)
    else:package({'app.so':compile_app(sdk,table if args.private_profile else None)},sdk,info,args.private_profile,args.dev)

if __name__=='__main__':main()
