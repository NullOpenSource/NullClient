"""Local sandbox transport, not a learning algorithm. Python standard library only."""
import json
import os
import time
from pathlib import Path


class SandboxBridge:
    def __init__(self, ml_directory, timeout=10.0):
        self.directory = Path(ml_directory)
        self.timeout = timeout
        self.sequence = 0

    def batch(self, actions):
        """actions: {environment_id: (direction, jump, hook, aim_x, aim_y)}.

        Use direction=-2 for an episode reset. One outstanding batch per client.
        Every environment receives its own action; physics advances on the game thread.
        """
        if not actions or len(actions) > 16:
            raise ValueError("Expected 1-16 environment actions")
        rows = []
        for env, action in actions.items():
            if not isinstance(env, int) or not 0 <= env < 16 or len(action) != 5:
                raise ValueError("Invalid environment/action shape")
            d, jump, hook, x, y = action
            if any(type(v) is not int for v in action):
                raise ValueError("Actions must contain integers")
            if not -2 <= d <= 1 or jump not in (0, 1) or hook not in (0, 1) or not -10000 <= x <= 10000 or not -10000 <= y <= 10000:
                raise ValueError("Action out of range")
            rows.append(f"{env} {d} {jump} {hook} {x} {y}")
        self.directory.mkdir(parents=True, exist_ok=True)
        request = self.directory / "request.txt"
        if request.exists():
            raise RuntimeError("An earlier request is pending; do not overwrite it")
        self.sequence = max(self.sequence + 1, int(time.time()) % 2_000_000_000)
        temporary = self.directory / "request.tmp"
        temporary.write_text(str(self.sequence) + "\n" + "\n".join(rows) + "\n", encoding="ascii")
        os.replace(temporary, request)
        deadline = time.monotonic() + self.timeout
        while time.monotonic() < deadline:
            try:
                reply = json.loads((self.directory / "reply.json").read_text(encoding="utf-8"))
            except (FileNotFoundError, json.JSONDecodeError, PermissionError):
                reply = {}
            if reply.get("sequence") == self.sequence and not request.exists():
                if not reply.get("ok"):
                    raise RuntimeError("Batch rejected or observation write failed; inspect/reset environments")
                observations = {}
                for env in actions:
                    path = self.directory / f"environment-{env}.jsonl"
                    # Prototype transport stores an append-only history for inspection.
                    with path.open("rb") as stream:
                        stream.seek(0, os.SEEK_END)
                        length = stream.tell()
                        stream.seek(max(0, length - 65536))
                        last = stream.read().splitlines()[-1]
                    observations[env] = json.loads(last)
                return observations
            time.sleep(0.01)
        raise TimeoutError("Client did not reply. Keep the client running with null_ml_enabled 1 and null_ml_bridge 1; pending request was preserved.")

    def reset(self, environment_ids):
        return self.batch({env: (-2, 0, 0, 0, -1) for env in environment_ids})
