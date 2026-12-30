import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from native_constants import chunk_count, kernel_version
import world_bounds

class NativeConstantsTests(unittest.TestCase):
    def test_live_headers(self):
        self.assertEqual(world_bounds.HALF, 20000)
        self.assertTrue(kernel_version().startswith("karma-terrain-"))

    def test_compact_and_formatted_headers(self):
        with tempfile.TemporaryDirectory(dir=Path.cwd()) as tmp:
            root = Path(tmp)
            (root / "src").mkdir()
            for eq in ("=", " = ", " =\n "):
                (root / "src/NativeRuntime.h").write_text(f'char KernelVersion[]{eq}"test";')
                self.assertEqual(kernel_version(root), "test")
                bounds = root / "src/WorldBounds.h"
                bounds.write_text(f"int HalfChunks=9, Chunks{eq}18;")
                self.assertEqual(chunk_count(root), 18)
                bounds.write_text("int HalfChunks=9;")
                with self.assertRaisesRegex(ValueError, "WorldBounds"):
                    chunk_count(root)
