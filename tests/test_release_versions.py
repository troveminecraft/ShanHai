"""Keep diagnostic identities tied to the installable manifests on each platform."""
import json
import importlib.util
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

class ReleaseVersionTests(unittest.TestCase):
    def test_diagnostics_match_available_manifests(self):
        header = (ROOT / 'src/ReleaseVersions.h').read_text('utf-8')
        pairs = [('Windows', 'ports/windows-client/manifest.json'),
                 ('Terrain', 'manifest.json'),
                 ('Structures', 'experiments/vanilla-structure-runtime/manifest.json')]
        checked = 0
        for key, name in pairs:
            manifest = ROOT / name
            if not manifest.exists():
                continue  # Public Windows source omits private BDS manifests.
            with self.subTest(product=key):
                match = re.search(r'char\s+' + key + r'\[\]\s*=\s*"([^"]+)"', header)
                self.assertIsNotNone(match)
                self.assertEqual(match.group(1), json.loads(manifest.read_bytes())['version'])
                checked += 1
        self.assertGreaterEqual(checked, 1)

class LauncherPackageTests(unittest.TestCase):
    MOD_NAME = re.compile(r'^[A-Za-z0-9][A-Za-z0-9._-]*$')
    VARIANT = re.compile(r'^([a-z0-9_]+(/[a-z0-9_]+)?)?$')

    @classmethod
    def setUpClass(cls):
        spec = importlib.util.spec_from_file_location(
            'shanhai_package_windows', ROOT / 'ports/package_windows.py')
        cls.packaging = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(cls.packaging)
        cls.manifest = json.loads(
            (ROOT / 'ports/windows-client/manifest.json').read_bytes())
        cls.tooth = json.loads((ROOT / 'tooth.json').read_bytes())

    def test_mod_name_is_valid_for_launcher_content_package(self):
        name = self.manifest['name']
        self.assertIsNotNone(self.MOD_NAME.fullmatch(name))
        self.assertTrue(self.packaging.valid_mod_name(name))
        self.assertEqual(name, 'mountains-seas')
        self.assertNotIn(name, ('', '.', '..'))
        self.assertFalse(self.packaging.valid_mod_name('mountains&seas'))

    def test_old_names_are_declared_as_conflicts(self):
        conflicts = {item['name'] for item in self.manifest.get('conflicts', [])}
        self.assertTrue({'karma-worldgen-client', 'mountains&seas'} <= conflicts)

    def test_tooth_labels_and_game_labelled_assets_are_consistent(self):
        self.assertEqual(self.tooth['format_version'], 3)
        self.assertEqual(self.tooth['version'], self.manifest['version'])
        expected = {
            'client': ('26.51.9', '26.51', 'mountains-and-seas-0.4.0-Windows-MC1.26.51.01.zip'),
            'client_26_20': ('26.20.7', '26.20', 'mountains-and-seas-0.4.0-Windows-MC1.26.20.04.zip'),
        }
        variants = self.tooth['variants']
        self.assertEqual({variant['label'] for variant in variants}, set(expected))
        for variant in variants:
            label = variant['label']
            self.assertIsNotNone(self.VARIANT.fullmatch(label), label)
            self.assertEqual(variant['platform'], 'win-x64')
            lamina, game_line, filename = expected[label]
            self.assertEqual(
                variant['dependencies']['github.com/LiteLDev/LeviLamina#client'], lamina)
            self.assertEqual(
                self.packaging.asset_name(self.manifest['version'], game_line), filename)
            asset = variant['assets'][0]
            self.assertEqual(asset['type'], 'zip')
            self.assertEqual(asset['urls'], [
                'https://{{tooth}}/releases/download/v{{version}}/'
                + filename.replace(self.manifest['version'], '{{version}}')])
            self.assertEqual(asset['placements'], [{
                'type': 'dir',
                'src': self.manifest['name'] + '/',
                'dest': 'mods/' + self.manifest['name'] + '/',
            }])
            self.assertEqual(variant['preserve_files'], [
                'mods/' + self.manifest['name'] + '/client-config.json',
                'mods/' + self.manifest['name'] + '/seed-cache/**',
            ])

if __name__ == '__main__':
    unittest.main()
