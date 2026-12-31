"""Regression tests for save-tools crash artifacts, legacy headers, and packaged imports."""
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))

import save_database
import save_world
from level_dat import read_file, write_file


class MockDB:
    def __init__(self, items=()):
        self._data = dict(items)

    def iterate(self, start, end):
        for k in sorted(self._data):
            if start <= k < end:
                yield k, self._data[k]

    def __iter__(self):
        return iter(sorted(self._data))

    def __getitem__(self, key):
        return self._data[key]


def _empty_chunk_records(cx, cz):
    prefix = save_database.CHUNK.pack(cx, cz)
    return {
        prefix + bytes([43]): bytes(512) + save_database.EMPTY_BIOMES,
        prefix + bytes([44]): b'*',
        prefix + bytes([54]): save_database.FINAL,
        prefix + bytes([63]): bytes(8),
        prefix + bytes([64]): b'\x00\x0b',
        prefix + bytes([65]): b'\x00',
    }


class SaveDatabaseCrashArtifactTests(unittest.TestCase):
    def test_structure_plan_temp_and_corrupt_artifacts_do_not_crash(self):
        with tempfile.TemporaryDirectory() as tmp:
            world = Path(tmp)
            plan_dir = world / 'karma-structure-plans/village/0'
            plan_dir.mkdir(parents=True)
            plan = plan_dir / '1_2.json'
            plan.write_text(json.dumps({'bounds': [16, 60, 32, 31, 80, 47]}), 'utf-8')
            (plan_dir / '1_2.json.tmp').write_text('{incomplete', 'utf-8')
            (plan_dir / '1_2.json.corrupt-123').write_text('garbage', 'utf-8')
            protected, unknown = save_database.entity_areas(MockDB(), world)
            self.assertFalse(unknown)
            self.assertIn((1, 2), protected)
            self.assertIn((0, 1), protected)
            self.assertIn((2, 3), protected)

    def test_corrupt_structure_plan_falls_back_to_bak(self):
        with tempfile.TemporaryDirectory() as tmp:
            world = Path(tmp)
            plan_dir = world / 'karma-structure-plans/village/0'
            plan_dir.mkdir(parents=True)
            (plan_dir / '1_2.json').write_text('{broken', 'utf-8')
            (plan_dir / '1_2.json.bak').write_text(
                json.dumps({'bounds': [16, 60, 32, 31, 80, 47]}), 'utf-8')
            protected, unknown = save_database.entity_areas(MockDB(), world)
            self.assertFalse(unknown)
            self.assertIn((1, 2), protected)

    def test_orphaned_tmp_and_truncated_jsonl_block_candidates_instead_of_crashing(self):
        with tempfile.TemporaryDirectory() as tmp:
            world = Path(tmp)
            plan_dir = world / 'karma-structure-plans/village/0'
            plan_dir.mkdir(parents=True)
            (plan_dir / '9_9.json.tmp').write_text('{partial', 'utf-8')
            fossil_path = world / 'karma-native-fossil-plans.jsonl'
            fossil_path.write_bytes(
                b'{"payload":{"anchor":[5,6],"blocks":[[32,10,48]]}}\n'
                b'{"payload":{"anchor":[7,8],"blocks":['
            )
            frag_path = world / 'karma/structures/fossil-fragments.jsonl'
            frag_path.parent.mkdir(parents=True)
            frag_path.write_bytes(b'{"chunk":[3,4]}\n{"chunk":[')
            report = save_database.scan(MockDB(_empty_chunk_records(0, 0)), world)
            self.assertTrue(report['unresolvedActors'])
            self.assertEqual(len(report['candidates']), 1)
            row = report['candidates'][0]
            self.assertEqual(row['action'], 'blocked')
            self.assertIn('entity-player-or-structure', row['reasons'])

    def test_corrupt_entities_json_falls_back_to_bak(self):
        with tempfile.TemporaryDirectory() as tmp:
            world = Path(tmp)
            (world / 'karma-native-entities.json').write_text('{truncated', 'utf-8')
            (world / 'karma-native-entities.json.bak').write_text(
                json.dumps({'entries': {'igloo:3,-4': True}}), 'utf-8')
            protected, unknown = save_database.entity_areas(MockDB(), world)
            self.assertFalse(unknown)
            self.assertIn((3, -4), protected)


class SaveWorldCompatGateTests(unittest.TestCase):
    TEMPLATE = ROOT / 'tests/fixtures/void-world/level.dat'

    def test_locked_level_dat_with_legacy_level_dat_old(self):
        for patch in (20, 51):
            with self.subTest(patch=patch), tempfile.TemporaryDirectory() as tmp:
                world = Path(tmp)
                (world / 'karma').mkdir()
                v, n, tags = read_file(self.TEMPLATE)
                seed = tags['RandomSeed'][1]
                old_tags = dict(tags)
                old_tags[save_world.KEY] = (9, (3, [1, 26, patch, 0, 0]))
                write_file(world / 'level.dat_old', v, n, old_tags)
                new_tags = dict(tags)
                new_tags[save_world.KEY] = save_world.LOCKED
                new_tags[save_world.MARK] = (3, 1)
                write_file(world / 'level.dat', v, n, new_tags)
                self.assertEqual(save_world.gate_status(world)['level.dat_old'], 'plain')
                save_world.protect_copy(world, seed)
                status = save_world.gate_status(world)
                self.assertEqual(status['level.dat'], 'protected')
                self.assertEqual(status['level.dat_old'], 'protected')
                self.assertTrue(status['sidecar'])
                self.assertTrue((world / 'karma/level.dat_old.before-gate').is_file())

    def test_plain_legacy_level_dat_before_first_save(self):
        with tempfile.TemporaryDirectory() as tmp:
            world = Path(tmp)
            (world / 'karma').mkdir()
            v, n, tags = read_file(self.TEMPLATE)
            seed = tags['RandomSeed'][1]
            self.assertEqual(tags[save_world.KEY], (9, (3, [1, 26, 20, 0, 0])))
            write_file(world / 'level.dat', v, n, tags)
            self.assertEqual(save_world.gate_status(world)['level.dat'], 'plain')
            save_world.protect_copy(world, seed)
            self.assertEqual(save_world.gate_status(world)['level.dat'], 'protected')

    def test_invalid_compat_version_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            world = Path(tmp)
            (world / 'karma').mkdir()
            v, n, tags = read_file(self.TEMPLATE)
            seed = tags['RandomSeed'][1]
            tags[save_world.KEY] = (9, (3, [2, 26, 60, 0, 0]))
            write_file(world / 'level.dat', v, n, tags)
            self.assertEqual(save_world.gate_status(world)['level.dat'], 'unknown')
            with self.assertRaisesRegex(ValueError, 'Unknown compatibility version'):
                save_world.protect_copy(world, seed)


class VoidCandidatesPackagedImportTests(unittest.TestCase):
    def test_packaged_layout_imports_snow_layers_and_check_world(self):
        with tempfile.TemporaryDirectory() as tmp:
            mod = Path(tmp) / 'mods/mountains-seas'
            save_tools = mod / 'save-tools'
            rt_tools = mod / 'runtime/tools'
            rt_client = mod / 'runtime/ports/windows-client'
            save_tools.mkdir(parents=True)
            rt_tools.mkdir(parents=True)
            rt_client.mkdir(parents=True)
            shutil.copy2(ROOT / 'tools/void_candidates.py', save_tools / 'void_candidates.py')
            shutil.copy2(ROOT / 'tools/snow_layers.py', rt_tools / 'snow_layers.py')
            shutil.copy2(ROOT / 'tools/level_dat.py', rt_tools / 'level_dat.py')
            shutil.copy2(ROOT / 'ports/windows-client/check_world.py', rt_client / 'check_world.py')
            payload = bytearray(b'KW2\x00' + bytes(256))
            for _ in range(256):
                payload += struct.pack('<HHH', 1, 576, 1)
            data_file = Path(tmp) / 'chunk.bin'
            data_file.write_bytes(payload)
            script = (
                "import sys; from pathlib import Path; "
                "sys.path.insert(0, sys.argv[1]); "
                "import void_candidates, check_world; "
                "digest = void_candidates.validate(Path(sys.argv[2]).read_bytes()); "
                "assert len(digest) == 64"
            )
            subprocess.run(
                [sys.executable, '-I', '-B', '-c', script, str(save_tools), str(data_file)],
                check=True,
                cwd=tmp,
            )


if __name__ == '__main__':
    unittest.main()
