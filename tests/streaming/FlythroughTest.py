#!/usr/bin/env python3
"""Real-renderer streaming regression; timing is reported, gated on owner hardware separately."""
import os
import pathlib
import subprocess
import sys
import tempfile

if not (os.environ.get("DISPLAY") or os.environ.get("WAYLAND_DISPLAY")):
    sys.exit(77)
with tempfile.TemporaryDirectory(prefix="engine-stream-flight-") as temporary:
    archive = pathlib.Path(temporary) / "world.pack"
    subprocess.run([sys.argv[1], "--terrain-grid", str(archive), "96", "96"], check=True)
    run = subprocess.run(
        [sys.argv[2], "--archive", str(archive), "--frames", "480"],
        text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, check=True,
    )
    print(run.stdout, end="")
    if "near=1 HLOD=1 bodies=0 GPU=0" not in run.stdout:
        raise RuntimeError("fly-through did not exercise both representations with clean shutdown")

    blocker=pathlib.Path(temporary)/"not-a-directory"
    blocker.write_text("block")
    failed=subprocess.run([sys.argv[2],"--archive",str(archive),"--frames","1","--capture",str(blocker/"child")],text=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
    print(failed.stdout,end="")
    if failed.returncode==0 or "initialization cleanup GPU=0" not in failed.stdout:
        raise RuntimeError("failed initialization did not clean GPU resources before context teardown")
