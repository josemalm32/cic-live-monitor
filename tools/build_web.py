"""Build the preview of the web editor: the graphic view of the app as WebAssembly, in web/wasm/.

  python tools/build_web.py           needs Docker and the CFW SDK (--sdk or CFW_SDK)
  python tools/build_web.py --check   only tell whether web/wasm/ belongs to the present sources

The result is kept in Git, with the hash of what it was made from, so that the web needs no build.
"""
import argparse
import hashlib
import io
import json
import os
from pathlib import Path, PurePosixPath
import subprocess
import sys
import tarfile
import urllib.request

ROOT=Path(__file__).resolve().parents[1]
LOCK=json.loads((ROOT/'dependencies.lock.json').read_text())
OUT=ROOT/'web/wasm'
APP=['src/ui.c','src/core.c','src/screens.c','web/wasm/live.c']
HEADERS=['src/screens_ui.h','src/text.h','include/n57/ui.h','include/n57/core.h','include/n57/screens.h']
EXPORTS=['open','text','text_size','load','line','reason','signals','key','unit','min','max','engine','language','page',
         'shown','drive','draw','pixels','grid']

def digest():
    """Hash of everything that decides the result. Line endings do not count."""
    h=hashlib.sha256()
    for name in APP+HEADERS:
        h.update(name.encode()+b'\0'+(ROOT/name).read_bytes().replace(b'\r\n',b'\n')+b'\0')
    h.update(json.dumps([LOCK['lvgl'],LOCK['emscripten'],EXPORTS],sort_keys=True).encode())
    return h.hexdigest()

def engines():
    """Signals of every engine ECU, for the editor. Boost and power are worked out, as in n57_available()."""
    found={}
    for entry in json.loads((ROOT/'profiles/ef/coverage.json').read_text(encoding='utf8')):
        ids=found.setdefault(entry['ecu'],set());ids.update(int(i) for i in entry.get('signals',{}) if int(i)<32)
        if {3,4}<=ids:ids.add(32)
        if {0,5}<=ids:ids.add(33)
    lines=[json.dumps(k)+': '+json.dumps(sorted(v)) for k,v in sorted(found.items()) if v]
    return '{\n'+',\n'.join(lines)+'\n}\n'

def check():
    if (ROOT/'web/editor/engines.json').read_text()!=engines():return 'web/editor/engines.json is old: run python tools/build_web.py'
    built=json.loads((OUT/'build.json').read_text())
    if built['sources']!=digest():return 'web/wasm is older than the sources: run python tools/build_web.py'
    for name,wanted in built['files'].items():
        if hashlib.sha256((OUT/name).read_bytes().replace(b'\r\n',b'\n') if name.endswith('.mjs') else
                          (OUT/name).read_bytes()).hexdigest()!=wanted:return name+' is not the one that was built'
    return ''

def lvgl():
    """The pinned LVGL sources, in out/deps."""
    source=LOCK['lvgl']['source'];target=ROOT/'out/deps'/('lvgl-'+LOCK['lvgl']['upstream'][:7])
    if (target/'done').is_file():return target
    data=urllib.request.urlopen(source['url'],timeout=60).read()
    if hashlib.sha256(data).hexdigest()!=source['sha256']:raise ValueError('LVGL download SHA256 mismatch')
    with tarfile.open(fileobj=io.BytesIO(data),mode='r:gz') as tar:
        for member in tar:
            parts=PurePosixPath(member.name).parts[1:]
            if not member.isfile() or not parts or '..' in parts or not (parts[0]=='src' or parts==('lvgl.h',)):continue
            path=target.joinpath('lvgl',*parts);path.parent.mkdir(parents=True,exist_ok=True)
            path.write_bytes(tar.extractfile(member).read())
    (target/'done').write_text('')
    return target

def build(sdk):
    from build import sdk_check
    (ROOT/'web/editor/engines.json').write_text(engines(),newline='\n')
    sdk,_=sdk_check(sdk);deps=lvgl();work=ROOT/'out/wasm';work.mkdir(parents=True,exist_ok=True)
    flags='-Oz -DLV_CONF_INCLUDE_SIMPLE -I/app/include -I/conf -I/lvgl'
    script=f'''set -e
mkdir -p /tmp/o && cd /tmp/o
{{ find /lvgl/lvgl/src -name '*.c'; {' '.join('echo /app/'+p+';' for p in APP)} }} |
 xargs -P 6 -I{{}} sh -c 'emcc -std=gnu99 {flags} -c "$1" -o "$(echo "$1" | tr / _).o"' _ {{}}
emcc -Oz *.o -o /out/live.mjs -sMODULARIZE -sEXPORT_ES6 -sENVIRONMENT=web,node -sINITIAL_MEMORY=33554432 \\
 -sSTACK_SIZE=1048576 -sEXPORTED_FUNCTIONS={','.join('_live_'+e for e in EXPORTS)} -sEXPORTED_RUNTIME_METHODS=HEAPU8,UTF8ToString
'''
    config=work/'conf';config.mkdir(exist_ok=True)
    (config/'lv_conf.h').write_bytes((sdk/'include/lv_conf.h').read_bytes())
    mounts=[]
    for source,target in ((ROOT,'/app:ro'),(deps,'/lvgl:ro'),(config,'/conf:ro'),(work,'/out')):mounts+=['-v',f'{source}:{target}']
    subprocess.run(['docker','run','--rm','-i','--network','none',*mounts,LOCK['emscripten']['image'],'bash','-s'],
                   input=script.encode(),check=True)
    files={}
    for name in ('live.mjs','live.wasm'):
        data=(work/name).read_bytes();(OUT/name).write_bytes(data);files[name]=hashlib.sha256(data).hexdigest()
        print(name,len(data),'bytes')
    (OUT/'build.json').write_text(json.dumps({'sources':digest(),'files':files},indent=2)+'\n',newline='\n')

def main():
    p=argparse.ArgumentParser(description=__doc__,formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--check',action='store_true')
    p.add_argument('--sdk',default=os.environ.get('CFW_SDK',ROOT.parent/'cic-plugin-framework/out/sdk'))
    args=p.parse_args()
    if args.check:sys.exit(check() or 0)
    build(args.sdk)

if __name__=='__main__':main()
