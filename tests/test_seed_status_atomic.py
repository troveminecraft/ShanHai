"""Unit tests for Windows PermissionError retry and temp-file cleanup on status writes."""
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'ports/windows-client'), str(ROOT / 'tools')]

import seed_progress
import seed_service


class SeedStatusAtomicTests(unittest.TestCase):
    def test_seed_service_atomic_json_retries_transient_permission_error(self):
        real_replace = os.replace
        calls = 0

        def flaky_replace(src, dst):
            nonlocal calls
            calls += 1
            if calls <= 4:
                raise PermissionError('sharing violation')
            return real_replace(src, dst)

        with tempfile.TemporaryDirectory() as tmp:
            dst = Path(tmp) / 'status.json'
            with patch.object(seed_service.os, 'replace', side_effect=flaky_replace), \
                 patch.object(seed_service.time, 'sleep'):
                seed_service.atomic_json(dst, {'state': 'ready', 'phase': '准备完成'})
            self.assertEqual(calls, 5)
            self.assertEqual(json.loads(dst.read_text('utf-8')), {'state': 'ready', 'phase': '准备完成'})
            self.assertEqual(list(Path(tmp).glob('*.tmp')), [])

    def test_seed_service_atomic_json_raises_and_cleans_up_persistent_permission_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            dst = Path(tmp) / 'status.json'
            with patch.object(seed_service.os, 'replace', side_effect=PermissionError('locked')) as mock_replace, \
                 patch.object(seed_service.time, 'sleep'):
                with self.assertRaises(PermissionError):
                    seed_service.atomic_json(dst, {'state': 'ready'})
            self.assertEqual(mock_replace.call_count, 20)
            self.assertFalse(dst.exists())
            self.assertEqual(list(Path(tmp).glob('*.tmp')), [])

    def test_progress_reporter_retries_transient_permission_error(self):
        real_replace = os.replace
        calls = 0

        def flaky_replace(src, dst):
            nonlocal calls
            calls += 1
            if calls <= 2:
                raise PermissionError('sharing violation')
            return real_replace(src, dst)

        with tempfile.TemporaryDirectory() as tmp:
            dst = Path(tmp) / 'status.json'
            reporter = seed_progress.ProgressReporter(dst, 0.0, 1.0)
            with patch.object(seed_progress.os, 'replace', side_effect=flaky_replace), \
                 patch.object(seed_progress.time, 'sleep'):
                reporter.update('正在计算', 0.5)
            self.assertEqual(calls, 3)
            data = json.loads(dst.read_text('utf-8'))
            self.assertEqual(data['phase'], '正在计算')
            self.assertAlmostEqual(data['progress'], 0.5)
            self.assertEqual(list(Path(tmp).glob('*.tmp')), [])

    def test_progress_reporter_suppresses_persistent_permission_error_and_cleans_up(self):
        with tempfile.TemporaryDirectory() as tmp:
            dst = Path(tmp) / 'status.json'
            reporter = seed_progress.ProgressReporter(dst, 0.0, 1.0)
            with patch.object(seed_progress.os, 'replace', side_effect=PermissionError('locked')) as mock_replace, \
                 patch.object(seed_progress.time, 'sleep'):
                reporter.update('正在计算', 0.5)
            self.assertEqual(mock_replace.call_count, 5)
            self.assertFalse(dst.exists())
            self.assertEqual(list(Path(tmp).glob('*.tmp')), [])


if __name__ == '__main__':
    unittest.main()
