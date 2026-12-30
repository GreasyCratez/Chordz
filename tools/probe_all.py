"""Runs the probe's independent parts side by side, then the speed test alone. python tools/probe_all.py [--wav] [--bank]
--bank: only the programs (what levelling needs)."""
import os, subprocess, sys
from pathlib import Path
root = Path(__file__).resolve().parents[1]
exe = str(root / "build" / ("probe.exe" if os.name == "nt" else "probe"))
only = "--bank" in sys.argv
(root / "build/demo").mkdir(parents=True, exist_ok=True)
names = ["bank%d" % k for k in range(4)] + ([] if only else ["chord", "play", "midi", "fold", "stress", "show"] + ["engines%d" % k for k in range(8)] + ["parts%d" % k for k in range(4)])
jobs = [(n, subprocess.Popen([exe, n] + (["--wav"] if n.startswith("bank") and "--wav" in sys.argv else []), cwd=root, stdout=subprocess.PIPE,
                             stderr=subprocess.STDOUT, text=True)) for n in names]
bad = 0
for n, j in jobs:
    print(j.communicate()[0], end=""); bad += j.returncode != 0
if not only:
    bad += subprocess.run([exe, "speed"], cwd=root).returncode != 0
sys.exit(1 if bad else 0)
