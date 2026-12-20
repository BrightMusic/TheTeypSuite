"""Build fm1-base's host simulator with emcc for Node (NODERAWFS: the real files), skipping the Pillow generators.
Usage: python build_host_node.py <repo root>  ->  app/build/host/thetapesuite_host.js"""
import os, sys, subprocess
from pathlib import Path

root = Path(sys.argv[1]).resolve()
os.chdir(root)
sys.path.insert(0, str(root / "base" / "tools"))
sys.argv = ["build.py", "app", "--host"]
os.environ["CC"] = "emcc"
import build  # noqa: E402

EMCC = os.path.join(os.environ["EMSDK"], "upstream", "emscripten", "emcc.py")
_run = subprocess.run
def run(cmd, *a, **k):
    s = " ".join(map(str, cmd)) if isinstance(cmd, (list, tuple)) else str(cmd)
    if "gen_font.py" in s or "gen_res.py" in s:
        return subprocess.CompletedProcess(cmd, 0, "", "")
    if isinstance(cmd, list) and cmd and cmd[0] == "emcc":
        cmd = [sys.executable, EMCC, *("-std=gnu99" if x == "-std=c99" else x for x in cmd[1:]), "-D_GNU_SOURCE"]
        if "-c" not in cmd and "-o" in cmd:          # the link: a Node program with the real file system
            i = cmd.index("-o")
            cmd[i + 1] = cmd[i + 1] + ".js"
            cmd += ["-sNODERAWFS=1", "-sALLOW_MEMORY_GROWTH=1", "-sSTACK_SIZE=4MB", "-sEXIT_RUNTIME=1"]
    return _run(cmd, *a, **k)
build.subprocess.run = run
build.gen_resources = lambda: None
build.main()
