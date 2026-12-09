import json
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from ml_bridge import SandboxBridge


class BridgeTests(unittest.TestCase):
    def test_action_validation(self):
        with tempfile.TemporaryDirectory() as directory:
            bridge = SandboxBridge(directory)
            for actions in ({}, {16: (0, 0, 0, 0, 1)}, {0: (0, 2, 0, 0, 1)}, {0: (0.0, 0, 0, 0, 1)}, {0: (0, 0, 0, 10001, 1)}):
                with self.assertRaises(ValueError):
                    bridge.batch(actions)
            self.assertFalse((Path(directory) / "request.txt").exists())

    def test_multi_environment_reply(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            def server():
                while not (root / "request.txt").exists():
                    time.sleep(0.001)
                lines = (root / "request.txt").read_text().splitlines()
                seq = int(lines[0])
                for line in lines[1:]:
                    env = int(line.split()[0])
                    (root / f"environment-{env}.jsonl").write_text(json.dumps({"environment": env, "tick": 1}) + "\n")
                (root / "reply.json").write_text(json.dumps({"sequence": seq, "ok": True}))
                (root / "request.txt").unlink()
            thread = threading.Thread(target=server, daemon=True)
            thread.start()
            result = SandboxBridge(directory, timeout=2).batch({0: (1, 0, 0, 1, 0), 3: (-1, 1, 0, -1, 0)})
            thread.join(timeout=2)
            self.assertEqual(set(result), {0, 3})
            self.assertEqual(result[3]["environment"], 3)

    def test_timeout_preserves_pending_action(self):
        with tempfile.TemporaryDirectory() as directory:
            bridge = SandboxBridge(directory, timeout=0.02)
            with self.assertRaises(TimeoutError):
                bridge.batch({0: (1, 0, 0, 1, 0)})
            original = (Path(directory) / "request.txt").read_bytes()
            with self.assertRaises(RuntimeError):
                bridge.reset([0])
            self.assertEqual(original, (Path(directory) / "request.txt").read_bytes())


if __name__ == "__main__":
    unittest.main()
