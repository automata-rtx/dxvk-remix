"""Exercise the CI checker with a small capture spanning two frames."""

import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


class CaptureTest(unittest.TestCase):
    checker = Path(__file__).resolve().parents[3] / "scripts-common" / "check_draw_diagnostics.py"
    first = dict(device=0, frame=12, draw=0, disposition="converted", reason="geometry")
    last = dict(first, frame=13)

    def run_capture(self, rows, expected):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "draws.jsonl"
            path.write_text("".join((r if isinstance(r, str) else json.dumps(r)) + "\n" for r in rows),
                            encoding="utf-8")
            proc = subprocess.run([sys.executable, str(self.checker), str(path),
                                   "--start", "12", "--count", "2", "--require", "converted",
                                   "--forbid", "missing_texture_hash"], capture_output=True, text=True)
        self.assertEqual(proc.returncode, expected, proc.stderr)
        if expected:
            self.assertIn("Draw diagnostics check failed", proc.stderr)
        else:
            self.assertEqual(json.loads(proc.stdout)["draws"], 3)

    def test_ordered_with_interleaved_device(self):
        self.run_capture([self.first, dict(self.first, device=1), dict(self.first, draw=1), self.last], 0)

    def test_failures(self):
        a, b = self.first, self.last
        for case in ([], [a], [a, a, b], [a, dict(a, draw=2), b], [b, a],
                     [dict(a, device=1), b], [a, dict(b, reason="missing_texture_hash")],
                     [dict(a, disposition="ignored"), dict(b, disposition="ignored")], [a, "{"]):
            with self.subTest(case=case):
                self.run_capture(case, 1)


if __name__ == "__main__":
    unittest.main()
