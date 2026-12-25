import os
from pathlib import Path
import shutil
import subprocess
import sys
import unittest

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
import build,build_web
SDK=Path(os.environ.get('CFW_SDK',ROOT.parent/'cic-plugin-framework/out/sdk'))

class WebTests(unittest.TestCase):
    def test_preview_is_up_to_date(self):
        self.assertEqual(build_web.check(),'')

    @unittest.skipUnless(shutil.which('node') and (SDK/'lvgl-sdk.json').is_file(),'needs Node.js and the CFW SDK')
    def test_preview_equals_the_app(self):
        out=ROOT/'out/host';out.mkdir(parents=True,exist_ok=True)
        exe=out/('parity.exe' if os.name=='nt' else 'parity');expected=out/'parity.txt'
        subprocess.run(['gcc','-std=gnu99','-Os','-DLV_CONF_INCLUDE_SIMPLE','-Iinclude','-isystem',str(SDK/'include'),
                        'src/ui.c','src/core.c','src/screens.c','tests/web/parity.c',*build.lvgl_link(out,SDK),'-lm',
                        '-o',str(exe)],cwd=ROOT,check=True,capture_output=True)
        text=subprocess.run([str(exe),'tests/web/screens.txt'],cwd=ROOT,check=True,capture_output=True,text=True).stdout
        lines=[l for l in text.splitlines() if l[:1].isdigit()] # LVGL prints a warning too
        self.assertEqual(len(set(lines)),20)
        expected.write_text('\n'.join(lines)+'\n')
        subprocess.run(['node','--test','tests/web/parity.test.mjs'],cwd=ROOT,check=True,stdout=subprocess.DEVNULL,
                       env=dict(os.environ,LIVE_PARITY=str(expected)))

    @unittest.skipUnless(shutil.which('node'),'needs Node.js')
    def test_modules(self):
        files=sorted(str(p) for p in (ROOT/'tests/web').glob('*.test.mjs'))
        subprocess.run(['node','--test',*files],cwd=ROOT,check=True,stdout=subprocess.DEVNULL)
