"""Full standalone build and verification of GreasyCratez Chordz.

    python tools/build_all.py [--wav]      (--wav also renders every program to build/demo/)

Order: parameter contract -> programs (one levelling step from the last probe) -> engine probe -> native build
(params.json) -> skin over the baked plates -> logo check -> tile and icon -> native + arm32 + arm64 + validator ->
host_sim -> preset report -> previews -> zip. The plates in tools/chassis/ are baked art (tools/render_plates.py, Blender);
this never runs Blender. Needs SDK 1.2, Pillow, NumPy and Zig (the SDK's own).
"""
import json
import os
import shutil
import subprocess
import sys
import zipfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

root = Path(__file__).resolve().parents[1]
os.chdir(root)
sdk = Path(os.environ.get("MPC_SDK", root.parents[1])).resolve()
hand = Path(os.environ.get("GC_HANDBOOK", sdk / "plugins/GreasyCratez-Handbook"))
py = sys.executable
SLUG = "chordz"


def run(*args, log=None):
    print(">", *args, flush=True)
    r = subprocess.run([str(a) for a in args], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    text = r.stdout.decode(errors="replace")
    print(text, flush=True)
    if log:
        Path("build/" + log).write_text(text, encoding="utf-8")
    r.check_returncode()
    return text


def main():
    ext = ".exe" if os.name == "nt" else ""
    dll = "build/native/%s.%s" % (SLUG, "dll" if ext else "dylib" if sys.platform == "darwin" else "so")
    sim = sdk / ".sdk-tools" / ("host_sim" + ext)
    report = sdk / ".sdk-tools" / ("preset_report_check" + ext)
    Path("build/demo").mkdir(parents=True, exist_ok=True)

    run(py, "tools/panel.py")
    run(py, "tools/bank.py", *(["--level"] if all(Path("build/levels%d.txt" % k).exists() for k in range(4)) else []))
    run(py, "tools/build_probe.py")
    run(py, "tools/probe_all.py", *(["--wav"] if "--wav" in sys.argv else []), log="probe.log")

    run(py, sdk / "tools/build.py", root, "--target", "native", log="native.log")
    if Path("tools/make_skin.py").exists():
        shutil.rmtree("skins", ignore_errors=True)
        run(py, "tools/make_skin.py", "build/params.json", "skins", "--preview", "docs/skin-preview", log="skin.log")
        if (hand / "tools/logo_check.py").exists():
            run(py, hand / "tools/logo_check.py", root)
        if Path("build/tile_art.png").exists():
            run(py, sdk / "tools/make_tile.py", root, "--background", "build/tile_art.png", "--dim", "0.14", "--blur", "0",
                "--accent", "#c4f654", "--font", "tools/fonts/TitilliumWeb-Black.ttf", "--name", "CHORDZ", "--preview", "build/grid.png")

    run(py, sdk / "tools/build.py", root, log="sdk.log")
    jobs = [([sim, dll, "test", "--wav", "build/test.wav"], "host.log"), ([py, sdk / "tools/preview_ui.py", root], "preview.log")]
    if report.exists():
        jobs.append(([report, dll], "preset.log"))
    else:
        print("Preset reporting checker unavailable. Run before release.")
    with ThreadPoolExecutor() as pool:                       # they only read the finished build
        for done in [pool.submit(run, *cmd, log=log) for cmd, log in jobs]:
            done.result()
    dest = root / "docs/skin-preview/sdk"
    dest.mkdir(exist_ok=True, parents=True)
    for path in Path("build/preview").glob("TUI*.png"):
        shutil.copy(path, dest)

    run(py, sdk / "tools/package.py", root)
    ver = json.loads(Path("plugin.json").read_text(encoding="utf-8"))["version"]
    with zipfile.ZipFile("dist/%s-%s-mpc.zip" % (SLUG, ver)) as z:
        assert z.testzip() is None
        for arch in ("arm32", "arm64"):
            assert any(n.endswith("VST/%s-%s.so" % (SLUG, arch)) for n in z.namelist())
    print("Chordz standalone build and tests complete.")


if __name__ == "__main__":
    main()
