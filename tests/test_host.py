import os
from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]

class CoreTests(unittest.TestCase):
    def test_engines(self):
        exe=ROOT/'out/host/test_engines.exe'
        exe.parent.mkdir(parents=True,exist_ok=True)
        subprocess.run(['gcc','-std=c99','-Wall','-Wextra','-Werror','-Iinclude',
                        'tests/test_engines.c','src/core.c','src/profile.c','-o',str(exe)],
                       cwd=ROOT,check=True)
        subprocess.run([str(exe)],cwd=ROOT,check=True)

    def test_tda_check(self):
        exe=ROOT/'out/host/test_tda_check.exe'
        exe.parent.mkdir(parents=True,exist_ok=True)
        subprocess.run(['gcc','-std=c99','-Wall','-Wextra','-Werror','-Iinclude',
                        'tests/test_tda_check.c','-o',str(exe)],cwd=ROOT,check=True)
        subprocess.run([str(exe)],cwd=ROOT,check=True)

    def test_control(self):
        exe=ROOT/'out/host/test_control.exe';exe.parent.mkdir(parents=True,exist_ok=True)
        subprocess.run(['gcc','-std=c99','-pedantic','-Wall','-Wextra','-Werror','-Iinclude',
                        'tests/test_control.c','src/control.c','-o',str(exe)],cwd=ROOT,check=True)
        subprocess.run([str(exe)],cwd=ROOT,check=True)

    def test_module(self):
        sdk=Path(os.environ.get('CFW_SDK_DIR',ROOT.parent/'cic-plugin-framework'))
        exe=ROOT/'out/host/test_module.exe'
        exe.parent.mkdir(parents=True,exist_ok=True)
        subprocess.run(['gcc','-std=c99','-Wall','-Wextra','-Werror','-DN57_MODULE_TEST',
                        '-Iinclude','-I'+str(sdk/'include'),'tests/test_module.c','src/module.c',
                        'src/bmw.c','src/client.c','src/control.c','src/core.c','-lm','-lpthread','-o',str(exe)],cwd=ROOT,check=True)
        subprocess.run([str(exe)],cwd=ROOT,check=True)

    def test_bmw(self):
        exe=ROOT/'out/host/test_bmw.exe'
        exe.parent.mkdir(parents=True,exist_ok=True)
        subprocess.run(['gcc','-std=c99','-Wall','-Wextra','-Werror','-Iinclude','tests/test_bmw.c','src/bmw.c',
                        'src/client.c','src/control.c','src/core.c','-lm','-o',str(exe)],cwd=ROOT,check=True)
        subprocess.run([str(exe)],cwd=ROOT,check=True)

    def test_profile_storage(self):
        out = ROOT / 'out/host'
        out.mkdir(parents=True, exist_ok=True)
        (out/'export').mkdir(exist_ok=True)
        exe = out / ('test_profile_storage.exe' if os.name == 'nt' else 'test_profile_storage')
        subprocess.run(['gcc', '-std=c99', '-Wall', '-Wextra', '-Werror', '-Iinclude',
                        'tests/test_profile_storage.c', 'src/core.c', 'src/profile.c',
                        'src/storage.c', '-lm', '-o', str(exe)],cwd=ROOT,check=True)
        subprocess.run([str(exe)],cwd=ROOT,check=True)
        logs=list((out/'logs').glob('session-*.csv'))
        self.assertLessEqual(sum(p.stat().st_size for p in logs),2048)
        self.assertTrue(all(p.stat().st_size<=512 for p in logs))
        self.assertGreater(len(list((out/'export').glob('N57_EXPORT/export-*/session-*.csv'))),0)

    def test_freeze_navigation_and_request_guard(self):
        exe=ROOT/'out/host/test_freeze.exe'
        exe.parent.mkdir(parents=True,exist_ok=True)
        subprocess.run(['gcc','-std=c99','-Iinclude','tests/test_freeze.c','src/core.c',
                        'src/profile.c','-lm','-o',str(exe)],cwd=ROOT,check=True)
        subprocess.run([str(exe)],cwd=ROOT,check=True)

    def test_core(self):
        out = ROOT / 'out/host'
        out.mkdir(parents=True, exist_ok=True)
        exe = out / ('test_core.exe' if os.name == 'nt' else 'test_core')
        subprocess.run(['gcc', '-std=c99', '-pedantic', '-Wall', '-Wextra', '-Werror',
                        '-Iinclude', 'tests/test_core.c', 'src/core.c', '-lm', '-o', str(exe)],
                       cwd=ROOT, check=True)
        subprocess.run([str(exe)], cwd=ROOT, check=True)

if __name__ == '__main__':
    unittest.main()
