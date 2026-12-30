import json
import tempfile
import unittest
from pathlib import Path
from check_world import check_installation

class Installation(unittest.TestCase):
    def test_disabled_missing_wrong_line_and_reenabled(self):
        with tempfile.TemporaryDirectory() as tmp:
            mod=Path(tmp)/'1.26.60.05/mods/mountains-seas'
            (mod/'runtime').mkdir(parents=True)
            manifest=mod/'manifest.json'
            closed=mod/'manifest.json.close'
            target=mod/'runtime/game-target.json'
            manifest.write_text(json.dumps(dict(name=mod.name,version='test',entry='karma-worldgen-client.dll')))
            with self.assertRaises(ValueError): check_installation(mod)
            (mod/'karma-worldgen-client.dll').touch()
            target.write_text('{"gameLine":"26.51"}')
            with self.assertRaises(ValueError): check_installation(mod)
            target.write_text('{"gameLine":"26.60"}')
            manifest.rename(closed)
            with self.assertRaises(ValueError): check_installation(mod)
            closed.rename(manifest)
            self.assertEqual(check_installation(mod)['loadedInGame'],'unknown')

if __name__=='__main__': unittest.main()
