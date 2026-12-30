"""Compiles tests/probe.cpp to build/probe.exe."""
import os
import subprocess
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[1]
sdk = Path(os.environ.get("MPC_SDK", root.parents[1])).resolve()
sys.path.insert(0, str(sdk / "tools"))
from build import find_zig  # noqa: E402

out = root / "build" / ("probe.exe" if os.name == "nt" else "probe")
out.parent.mkdir(exist_ok=True)
sys.exit(subprocess.run(find_zig() + ["c++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-I" + str(sdk / "framework"),
                                      "-o", str(out), str(root / "tests/probe.cpp")] + sys.argv[1:]).returncode)
