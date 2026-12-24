import importlib.util
import hashlib
import json
from pathlib import Path
import tempfile
import unittest
import zipfile
import subprocess
from unittest.mock import patch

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

    def test_native_vehicle_entry(self):
        import configparser
        config = configparser.ConfigParser(interpolation=None)
        config.read(ROOT/'packaging/plugin.ini', encoding='utf8')
        plugin = config['plugin']
        self.assertEqual(plugin['id'], 'n57-monitor')
        self.assertEqual(plugin['menu'], 'VehicleInformation')
        self.assertEqual(plugin['type'], 'native')
        self.assertEqual(plugin['lib'], 'n57_monitor.so')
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
            for name in ('cicfw/module.h','cicfw/gfx.h','cicfw/lvgl.h',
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
    def test_hung_legacy_toolchain_is_bounded_and_retried(self):
        spec=importlib.util.spec_from_file_location('n57_build',ROOT/'tools/build.py')
        build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
        compiler=build.Compiler();compiler.sh4=True
        with patch.object(build.subprocess,'run',side_effect=[subprocess.TimeoutExpired('gcc',45),
                         subprocess.CompletedProcess('gcc',0,'ok','')]) as run:
            self.assertEqual(compiler.run(['-v']),'ok')
            self.assertEqual(run.call_count,2)
            self.assertEqual(run.call_args.kwargs['timeout'],45)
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

    def test_static_source_integrity(self):
        spec=importlib.util.spec_from_file_location('n57_build',ROOT/'tools/build.py')
        build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
        with tempfile.TemporaryDirectory() as t:
            with self.assertRaisesRegex(ValueError,'pinned LVGL'):
                build.static_sources(Path(t))

    def test_release_inventory_and_link_policy(self):
        import struct
        spec=importlib.util.spec_from_file_location('verify',ROOT/'tools/verify_package.py')
        verify=importlib.util.module_from_spec(spec);spec.loader.exec_module(verify)
        self.assertEqual(verify.BINARIES,{'n57_monitor.so','n57-collect','n57-render','n57-restore'})
        self.assertNotIn('n57-d73-ident.profile',verify.REQUIRED)
        self.assertIn('LVGL-LICENCE.txt',verify.REQUIRED)
        # Minimal dynamic section with one DT_NEEDED entry.
        image=bytearray(256)
        struct.pack_into('<I',image,32,64)
        struct.pack_into('<HHH',image,46,40,2,0)
        struct.pack_into('<10I',image,64,0,6,0,0,144,8,1,0,0,0)
        struct.pack_into('<10I',image,104,0,3,0,0,152,104,0,0,0,0)
        struct.pack_into('<II',image,144,1,0)
        for lib in ('libc.so.2','libcicfw-lvgl8.so.1','libcicfw-ui.so.1'):
            image[152:]=lib.encode()+bytes(1)
            if lib=='libc.so.2':
                self.assertEqual(verify.verify_renderer_link(image,'libcicfw-lvgl8.so.1'),[lib])
            else:
                with self.assertRaisesRegex(ValueError,'static LVGL'):
                    verify.verify_renderer_link(image,'libcicfw-lvgl8.so.1')

    def test_ui_compiles_only_plugin_sources(self):
        spec=importlib.util.spec_from_file_location('n57_build',ROOT/'tools/build.py')
        build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
        from unittest.mock import Mock
        compiler=Mock()

        with patch.object(build,'sha',return_value='0'*64):
            build.build_ui(compiler,Path('/exported/sdk'))
        self.assertEqual([call.args[0] for call in compiler.compile.call_args_list],[ROOT/'src/ui.c'])

if __name__=='__main__':unittest.main()
