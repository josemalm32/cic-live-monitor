"""Verify app-only package contents, receipt, checksums and target ELF files."""
import hashlib
import json
from pathlib import Path
import struct
import sys
import zipfile

BINARIES={'n57_monitor.so','n57-render','n57-restore','n57-collect'}
REQUIRED=BINARIES | {'plugin.ini','dependencies.lock.json','LVGL-LICENCE.txt'}
PREFIX='plugins/n57-monitor/'

def profile_files():
    root = Path(__file__).resolve().parents[1] / 'profiles'
    files = {}
    for path in root.rglob('*.profile'):
        name = path.name
        if path.parent.name == 'candidates' and (root / 'ef' / name).exists():
            name = 'candidate-' + name
        if name in files:
            raise ValueError('Duplicate profile: ' + name)
        files[name] = path
    if len(files) < 90 or len(list((root / 'ef').glob('*.profile'))) < 85:
        raise ValueError('Incomplete profile catalog')
    return files

def verify_renderer_link(data,soname):
    """No production process may load either shared CFW UI library."""
    shoff,=struct.unpack_from('<I',data,32)
    entsize,count,_=struct.unpack_from('<HHH',data,46)
    sections=[struct.unpack_from('<10I',data,shoff+i*entsize) for i in range(count)]
    needed=[]
    for section in sections:
        if section[1]!=6:continue
        strings=sections[section[6]]
        for off in range(section[4],section[4]+section[5],8):
            tag,value=struct.unpack_from('<II',data,off)
            if tag!=1:continue
            start=strings[4]+value
            needed.append(data[start:data.index(b'\0',start)].decode('ascii'))
    if not needed or any(lib==soname or 'lvgl' in lib or 'libcicfw-ui' in lib for lib in needed):
        raise ValueError('Production requires static LVGL and no shared CFW UI')
    return needed

def check_profile(data):
    lines=data.decode('ascii').splitlines()
    for field in ('N57PROFILE 3','verified 1','target 12','tester f7','dtc 1802FFFF 58',
                  'provenance b9772cfebd0a5919f6a8017e827bbee6f40980ba049d59049ee27b72661a506f'):
        if lines.count(field)!=1:raise ValueError('Unexpected D73N57B0 profile')
    identities=[line[9:] for line in lines if line.startswith('identity ')]
    if len(identities)!=1 or not bytes.fromhex(identities[0]).startswith(bytes.fromhex('5a80')):
        raise ValueError('Missing KWP identification')

def verify_package(path):
    with zipfile.ZipFile(path) as z:
        names=z.namelist()
        if 'receipt.json' not in names:raise ValueError('Missing receipt')
        receipt=json.loads(z.read('receipt.json'))
        profiles = profile_files()
        required = REQUIRED | set(profiles)
        for name, source in profiles.items():
            if name == 'dde.profile' and receipt.get('private_profile'):
                continue
            if PREFIX+name not in names or z.read(PREFIX+name) != source.read_bytes():
                raise ValueError('Missing or changed profile: ' + name)
        if len(set(names))!=len(names) or set(names)!={PREFIX+p for p in required}|{'receipt.json'}:
            raise ValueError('Package must contain only the independent app and receipt')
        if set(receipt['files'])!=required:raise ValueError('Receipt does not cover every file')
        if receipt.get('private_profile'):check_profile(z.read(PREFIX+'dde.profile'))
        if receipt.get('lvgl_link')!='static':raise ValueError('Static LVGL required')
        if receipt['dependencies']!=json.loads((Path(__file__).resolve().parents[1]/'dependencies.lock.json').read_text()):
            raise ValueError('Package differs from project lock')
        for name,expected in receipt['files'].items():
            data=z.read(PREFIX+name)
            if len(data)!=expected['bytes'] or hashlib.sha256(data).hexdigest()!=expected['sha256']:
                raise ValueError('Receipt hash/size mismatch: '+name)
        for name in BINARIES:
            data=z.read(PREFIX+name)
            if data[:6]!=b'\x7fELF\x01\x01' or struct.unpack_from('<H',data,18)[0]!=42:
                raise ValueError('Not SH4 ELF32 little-endian: '+name)
            if struct.unpack_from('<H',data,16)[0]!=(3 if name.endswith('.so') else 2):
                raise ValueError('Unexpected ELF type: '+name)
            verify_renderer_link(data,receipt['dependencies']['lvgl']['soname'])
            for marker in (b'--gfx-reference',b'--moip-check',b'--ioc-check',b'--ioc-link',b'--identify',b'--demo',b'ECU_IDENTIFICATION_OK',b'/usr/bin/pidin',b'DEMO',b'gfx comparison:',b'/bin/sloginfo'):
                if marker in data:raise ValueError('Lab mode in '+name+': '+repr(marker))
            if any(str(home).encode() in data for home in (Path.home(),Path.home().as_posix())):
                raise ValueError('Local path in '+name)
        plugin=z.read(PREFIX+'plugin.ini').decode()
        metadata=plugin.splitlines()
        expected = {'id':'n57-monitor', 'name':'BMW CIC Live Monitor', 'type':'native',
                    'lib':'n57_monitor.so', 'menu':'VehicleInformation', 'autostart':'0',
                    'version':receipt['version']}
        for key, value in expected.items():
            if [x for x in metadata if x.startswith(key+'=')] != [key+'='+value]:
                raise ValueError('Invalid N57 plugin field: '+key)
        if receipt.get('menu') != expected['menu']:
            raise ValueError('Receipt destination mismatch')
        framework_abi=receipt['dependencies']['cfw']['framework_abi']
        if f'min_framework={framework_abi}' not in metadata or 'type=native' not in metadata:
            raise ValueError('Missing mandatory CFW dependency')
        if receipt['dependencies']!=json.loads(z.read(PREFIX+'dependencies.lock.json')):
            raise ValueError('Dependency lock mismatch')
        if receipt['cfw']['lvgl_contract']!=receipt['dependencies']['lvgl']['contract']:
            raise ValueError('LVGL contract mismatch')
        unpinned=receipt.get('cfw_sdk')=='unpinned-development'
        if not receipt['cfw']['revision'] or (receipt['cfw']['dirty_headers'] and not unpinned) or \
           (not unpinned and receipt['cfw']['revision']!=receipt['dependencies']['cfw']['revision']):
            raise ValueError('Unpinned/dirty SDK')
    return receipt

if __name__=='__main__':
    r=verify_package(Path(sys.argv[1]))
    print('Package verified:',r['app'],r['version'],len(r['files']),'files; SH4; app only; no deploy')
