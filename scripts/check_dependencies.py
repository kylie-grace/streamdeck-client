"""Require the reviewed, history-preserving sibling WebSockets dependency."""
from pathlib import Path
import subprocess
Import("env")

dependency = Path(env.subst("$PROJECT_DIR")).parent / "arduino-websockets"
expected = "17fcda87117fe65abb1b5b1315fed80ee125dfdb"
head = subprocess.check_output(["git", "-C", str(dependency), "rev-parse", "HEAD"], text=True).strip()
dirty = subprocess.check_output(["git", "-C", str(dependency), "status", "--porcelain"], text=True).strip()
if head != expected or dirty:
    raise RuntimeError("WebSockets dependency differs from the reviewed frame-limit fix; see docs/BUILD.md")
