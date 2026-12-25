import importlib.util
import hashlib
import json
from pathlib import Path
import tempfile
import unittest
import zipfile

ROOT=Path(__file__).resolve().parents[1]

class BuildTests(unittest.TestCase):
    def test_profile_inventory(self):
        spec = importlib.util.spec_from_file_location('verify', ROOT/'tools/verify_package.py')
        verify = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(verify)
        files = verify.profile_files()
        self.assertEqual(set(files.values()), set((ROOT/'profiles').rglob('*.profile')))
        self.assertEqual(len(files), len(set(k.lower() for k in files)))
        self.assertEqual(files['MSV70.profile'], ROOT/'profiles/ef/MSV70.profile')
        self.assertIn('candidate-MSV70.profile', files)

    def test_vehicle_entry(self):
        import configparser
        config = configparser.ConfigParser(interpolation=None)
        config.read(ROOT/'packaging/plugin.ini', encoding='utf8')
        plugin = config['plugin']
        self.assertEqual(plugin['id'], 'n57-monitor')
        self.assertEqual(plugin['menu'], 'VehicleInformation')
        self.assertEqual(plugin['type'], 'app')
        self.assertNotIn('lib', plugin)
        self.assertEqual(plugin['autostart'], '0')
        lock = json.loads((ROOT/'dependencies.lock.json').read_text())
        self.assertEqual(plugin.getint('min_framework'), lock['cfw']['framework_abi'])
        self.assertIn('#define N57_VERSION "' + plugin['version'] + '"',
                      (ROOT/'include/n57/core.h').read_text(encoding='utf8'))

    def test_diagnosis_client_is_the_pinned_copy(self):
        lock = json.loads((ROOT/'dependencies.lock.json').read_text())
        base = ROOT/'third_party/cfw-diag'
        found = {p.relative_to(base).as_posix(): hashlib.sha256(p.read_bytes().replace(b'\r\n', b'\n')).hexdigest()
                 for p in base.rglob('*') if p.is_file() and p.name != 'SOURCE.txt'}
        self.assertEqual(found, lock['cfw']['diagnosis_client'])
        self.assertIn(lock['cfw']['revision'], (base/'SOURCE.txt').read_text())

    def test_self_consistent_but_unpinned_headers_are_rejected(self):
        spec=importlib.util.spec_from_file_location('n57_build',ROOT/'tools/build.py')
        build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
        with tempfile.TemporaryDirectory() as t:
            sdk=Path(t);files={}
            for name in ('cicfw/app.h','cicfw/gfx.h','cicfw/lvgl.h',
                         'cicfw/lvgl_config.h','lvgl/lvgl.h','lv_conf.h'):
                path=sdk/'include'/name;path.parent.mkdir(parents=True,exist_ok=True)
                path.write_bytes(b'changed');files['include/'+name]=hashlib.sha256(b'changed').hexdigest()
            manifest=dict(files=files,revision=build.LOCK['cfw']['revision'],dirty_headers=False,
                          contract=build.LOCK['lvgl']['contract'],soname=build.LOCK['lvgl']['soname'])
            (sdk/'lvgl-sdk.json').write_text(json.dumps(manifest))
            with self.assertRaisesRegex(ValueError,'Unpinned SDK headers'):
                build.sdk_check(sdk)
            with self.assertRaisesRegex(ValueError,'library missing'):
                build.sdk_check(sdk,dev=True,platform='linux')

    def test_sdk_rejects_file_omitted_from_manifest(self):
        spec=importlib.util.spec_from_file_location('n57_build',ROOT/'tools/build.py')
        build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
        with tempfile.TemporaryDirectory() as t:
            sdk=Path(t);(sdk/'include').mkdir()
            (sdk/'include/untracked.h').write_bytes(b'changed')
            (sdk/'lvgl-sdk.json').write_text(json.dumps({'files':{}}))
            with self.assertRaisesRegex(ValueError,'inventory'):
                build.sdk_check(sdk,dev=True)

    def test_reference_revision_matches_dependency_lock(self):
        spec=importlib.util.spec_from_file_location('reference_prepare',ROOT/'tools/prepare_reference.py')
        prepare=importlib.util.module_from_spec(spec);spec.loader.exec_module(prepare)
        lock=json.loads((ROOT/'dependencies.lock.json').read_text())
        self.assertEqual(prepare.REVISION,lock['ediabaslib_reference']['revision'])

    def test_incomplete_package_is_rejected(self):
        spec=importlib.util.spec_from_file_location('n57_verify',ROOT/'tools/verify_package.py')
        verify=importlib.util.module_from_spec(spec);spec.loader.exec_module(verify)
        with tempfile.TemporaryDirectory() as t:
            path=Path(t)/'bad.zip'
            with zipfile.ZipFile(path,'w') as z:z.writestr('plugins/n57-monitor/plugin.ini','[plugin]\nid=n57-monitor\n')
            with self.assertRaises(ValueError):verify.verify_package(path)

    def test_sdk_hash_is_enforced(self):
        spec=importlib.util.spec_from_file_location('n57_build',ROOT/'tools/build.py')
        build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
        with tempfile.TemporaryDirectory() as t:
            sdk=Path(t);(sdk/'include/cicfw').mkdir(parents=True)
            (sdk/'include/cicfw/module.h').write_bytes(b'changed')
            (sdk/'lvgl-sdk.json').write_text(json.dumps({'files':{
                'include/cicfw/module.h':'0'*64}}))
            with self.assertRaisesRegex(ValueError,'hash'):
                build.sdk_check(sdk,dev=True)

    def test_release_inventory_and_link_policy(self):
        import struct
        spec=importlib.util.spec_from_file_location('verify',ROOT/'tools/verify_package.py')
        verify=importlib.util.module_from_spec(spec);spec.loader.exec_module(verify)
        self.assertEqual(verify.BINARIES,{'app.so'})
        self.assertNotIn('n57-d73-ident.profile',verify.REQUIRED)
        self.assertIn('LVGL-LICENCE.txt',verify.REQUIRED)
        # Minimal dynamic section with one DT_NEEDED entry.
        image=bytearray(256)
        struct.pack_into('<I',image,32,64)
        struct.pack_into('<HHH',image,46,40,2,0)
        struct.pack_into('<10I',image,64,0,6,0,0,144,8,1,0,0,0)
        struct.pack_into('<10I',image,104,0,3,0,0,152,104,0,0,0,0)
        struct.pack_into('<II',image,144,1,0)
        image[152:]=b'libc.so.2'+bytes(1)
        self.assertEqual(verify.needed_libraries(image),['libc.so.2'])
        image[144]=0
        self.assertEqual(verify.needed_libraries(image),[])

    def test_the_app_is_every_source_of_the_plugin(self):
        spec=importlib.util.spec_from_file_location('n57_build',ROOT/'tools/build.py')
        build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
        self.assertEqual(sorted(build.SOURCES),sorted(p.stem for p in (ROOT/'src').glob('*.c')))

if __name__=='__main__':unittest.main()
