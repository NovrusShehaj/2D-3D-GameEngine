#!/usr/bin/env python3
"""Run the Linux jobs of .github/workflows/ci.yml locally in podman containers.

Each job (and matrix entry) gets a fresh shallow clone of the commit and a fresh
container of the job's runner image. The steps' `run:` scripts are taken
verbatim from the workflow, with ${{ matrix.* }} substituted, and run with
GitHub's semantics: default shell `bash -e {0}`, `shell: bash` as
`bash --noprofile --norc -eo pipefail {0}`, GITHUB_ENV carried between steps,
steps skipped after a failure unless `if: always()`, static `matrix.*`
conditions, job-level env and timeout. actions/checkout is replaced by the
clone; actions/upload-artifact copies the listed paths to the artifact folder
and honours if-no-files-found: error.

The ubuntu-24.04 runner image ships with tools the jobs assume (sudo, make,
gcc/g++, cmake, git, python3); a local image built from Ubuntu 24.04 with
those tools (runner-image/Containerfile) stands in for it. Jobs on other OSes
(Windows, macOS) cannot run here and are reported as not run; so is the
designated-GPU job, whose repository variable is unset.

Usage, from the repository root (needs podman, git and python3 with PyYAML):
  podman build -t localhost/ci-local/ubuntu-24.04-runner:latest \
      .agents/evidence/eng-p0-p1/local-ci/runner-image
  python3 .agents/evidence/eng-p0-p1/local-ci/run_ci_local.py --repo . \
      --branch <branch> --work build/ci-local/ws --out build/ci-local/run-1
The branch is cloned from the local repository, so commit first.
"""
import argparse
import concurrent.futures
import glob
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import time

import yaml

# Ubuntu 24.04 plus the preinstalled runner tools the steps assume (sudo,
# make/gcc, cmake, git, python3); built from runner-image/Containerfile.
RUNNER_IMAGES = {"ubuntu-24.04": "localhost/ci-local/ubuntu-24.04-runner:latest"}
RUNNER_BASELINE = {
    "ubuntu-24.04": (
        "echo \"runner image: $(. /etc/os-release; echo $PRETTY_NAME); $(gcc --version | head -1); "
        "$(cmake --version | head -1); $(python3 --version)\"\n"
    )
}
WORKSPACE = "/__w/2D-3D-GameEngine/2D-3D-GameEngine"
TEMP = "/__w/_temp"
EXPR = re.compile(r"\$\{\{\s*([^}]*?)\s*\}\}")


def substitute(text, matrix):
    def repl(match):
        expr = match.group(1)
        m = re.fullmatch(r"matrix\.(\w+)", expr)
        if not m:
            raise ValueError(f"unsupported expression: {expr}")
        return str(matrix[m.group(1)])

    return EXPR.sub(repl, text)


def step_kind(step, matrix):
    """Return 'always', 'success' or 'never' for the step's if: condition."""
    cond = step.get("if")
    if cond is None:
        return "success"
    cond = str(cond).strip()
    if cond == "always()":
        return "always"
    m = re.fullmatch(r"matrix\.(\w+)\s*==\s*'([^']*)'", cond)
    if m:
        return "success" if str(matrix.get(m.group(1))) == m.group(2) else "never"
    raise ValueError(f"unsupported if: {cond}")


def expand_jobs(workflow, only):
    out = []
    for job_id, job in workflow["jobs"].items():
        matrices = job.get("strategy", {}).get("matrix", {}).get("include") or [{}]
        for matrix in matrices:
            name = substitute(job.get("name", job_id), matrix)
            if only and job_id not in only and name not in only:
                continue
            out.append((job_id, name, job, matrix))
    return out


def plan_job(job_id, name, job, matrix):
    """Return (runnable, reason, image, steps) for one job instance."""
    if "if" in job:
        # The only conditional job is designated-graphics, which needs the
        # repository variable ENGINE_GL_RUNNER; it is unset, as on GitHub.
        return False, "job condition false (vars.ENGINE_GL_RUNNER is unset)", None, None
    runs_on = job["runs-on"]
    container = job.get("container")
    if container:
        image = f"docker.io/library/{container}" if "/" not in container else container
        baseline = None
    elif runs_on in RUNNER_IMAGES:
        image = RUNNER_IMAGES[runs_on]
        baseline = RUNNER_BASELINE[runs_on]
    else:
        return False, f"runs-on {runs_on} cannot run on this Linux host", None, None
    steps = []
    if baseline:
        steps.append({"name": f"Runner image ({runs_on} stand-in) versions", "kind": "success",
                      "shell": "bash", "run": baseline})
    for step in job["steps"]:
        kind = step_kind(step, matrix)
        uses = step.get("uses", "")
        label = substitute(step.get("name", uses or "run"), matrix)
        if uses.startswith("actions/checkout@"):
            steps.append({"name": "Checkout (emulated: fresh clone of the commit)", "kind": kind,
                          "checkout": True})
        elif uses.startswith("actions/upload-artifact@"):
            w = step["with"]
            steps.append({"name": label, "kind": kind, "upload": {
                "name": substitute(w["name"], matrix),
                "paths": [substitute(p, matrix) for p in str(w["path"]).split("\n") if p.strip()],
                "error": w.get("if-no-files-found", "warn") == "error"}})
        elif "run" in step:
            run = substitute(step["run"], matrix)
            shell = step.get("shell", "default")
            if shell not in ("bash", "default"):
                return False, f"shell {shell} not supported", None, None
            steps.append({"name": label, "kind": kind, "shell": shell, "run": run})
        else:
            raise ValueError(f"unsupported step in {name}: {step}")
    return True, "", image, steps


DRIVER_HEAD = r"""#!/bin/bash
set -u
failed=0
load_env() {
  if [ -s "$GITHUB_ENV" ]; then
    while IFS= read -r line; do [ -n "$line" ] && export "$line"; done < "$GITHUB_ENV"
  fi
}
run_step() {
  local idx=$1 kind=$2 shell=$3 name=$4 start rc
  if [ "$kind" = never ] || { [ "$kind" = success ] && [ "$failed" -ne 0 ]; }; then
    echo "##[step] $idx skipped :: $name"; return
  fi
  echo "##[group] $idx :: $name"
  start=$(date +%s)
  (
    load_env
    cd "$GITHUB_WORKSPACE" || exit 99
    if [ "$shell" = bash ]; then
      exec bash --noprofile --norc -eo pipefail "$RUNNER_TEMP/step-$idx.sh"
    else
      exec bash -e "$RUNNER_TEMP/step-$idx.sh"
    fi
  )
  rc=$?
  if [ "$rc" -eq 0 ]; then
    echo "##[step] $idx success ($(( $(date +%s) - start ))s) :: $name"
  else
    echo "##[step] $idx failure rc=$rc ($(( $(date +%s) - start ))s) :: $name"; failed=1
  fi
}
mark() {
  local idx=$1 kind=$2 what=$3 name=$4
  if [ "$kind" = never ] || { [ "$kind" = success ] && [ "$failed" -ne 0 ]; }; then
    echo "##[step] $idx skipped :: $name"
  else
    echo "##[$what] $idx :: $name"
  fi
}
"""


def write_job_files(job_dir, job, steps, sha, runner_label):
    temp = os.path.join(job_dir, "_temp")
    os.makedirs(temp, exist_ok=True)
    lines = [DRIVER_HEAD]
    env = {
        "CI": "true", "GITHUB_ACTIONS": "true", "GITHUB_SHA": sha,
        "GITHUB_WORKSPACE": WORKSPACE, "RUNNER_TEMP": TEMP, "RUNNER_OS": "Linux",
        "GITHUB_ENV": f"{TEMP}/github_env", "GITHUB_STEP_SUMMARY": f"{TEMP}/step_summary.md",
        "RUNNER_NAME": runner_label, "HOME": "/github/home",
    }
    env.update({k: str(v) for k, v in (job.get("env") or {}).items()})
    for k, v in env.items():
        lines.append(f"export {k}={shlex.quote(v)}")
    lines.append('mkdir -p "$HOME"; : > "$GITHUB_ENV"; : > "$GITHUB_STEP_SUMMARY"')
    for idx, step in enumerate(steps):
        name = shlex.quote(step["name"])
        if "run" in step:
            with open(os.path.join(temp, f"step-{idx}.sh"), "w") as f:
                f.write(step["run"])
            lines.append(f"run_step {idx} {step['kind']} {step['shell']} {name}")
        elif step.get("checkout"):
            lines.append(f"mark {idx} {step['kind']} checkout {name}")
        else:
            lines.append(f"mark {idx} {step['kind']} upload {name}")
    lines.append('echo "##[job] failed=$failed"')
    lines.append('exit "$failed"')
    with open(os.path.join(temp, "driver.sh"), "w") as f:
        f.write("\n".join(lines) + "\n")


def do_upload(src, dest_root, upload):
    dest = os.path.join(dest_root, upload["name"])
    found = 0
    for pattern in upload["paths"]:
        for path in glob.glob(os.path.join(src, pattern.strip())):
            if os.path.isfile(path):
                rel = os.path.relpath(path, src)
                target = os.path.join(dest, rel)
                os.makedirs(os.path.dirname(target), exist_ok=True)
                shutil.copy2(path, target)
                found += 1
    return found


def run_job(args, entry):
    job_id, name, job, matrix = entry
    slug = re.sub(r"[^A-Za-z0-9]+", "-", name).strip("-").lower()
    runnable, reason, image, steps = plan_job(job_id, name, job, matrix)
    result = {"job": name, "slug": slug}
    if not runnable:
        result.update(status="not run", reason=reason)
        return result
    job_dir = os.path.join(args.work, slug)
    if os.path.isdir(job_dir):
        shutil.rmtree(job_dir)
    src = os.path.join(job_dir, "src")
    subprocess.run(["git", "clone", "--quiet", "--no-hardlinks", "--depth", "1", "--single-branch",
                    "--branch", args.branch, f"file://{args.repo}", src], check=True)
    sha = subprocess.run(["git", "-C", src, "rev-parse", "HEAD"], capture_output=True, text=True,
                         check=True).stdout.strip()
    write_job_files(job_dir, job, steps, sha, f"local-podman {image.split('/')[-1]}")
    log_path = os.path.join(args.out, "logs", f"{slug}.log")
    timeout_min = int(job.get("timeout-minutes", 360)) + 10  # + runner baseline install
    cname = f"ci-local-{slug}"
    subprocess.run(["podman", "rm", "-f", cname], capture_output=True)
    cmd = ["timeout", "--kill-after=30", f"{timeout_min}m",
           "podman", "run", "--rm", "--name", cname, "--pull=never",
           "-v", f"{src}:{WORKSPACE}:Z", "-v", f"{os.path.join(job_dir, '_temp')}:{TEMP}:Z",
           "-w", WORKSPACE, image, "bash", f"{TEMP}/driver.sh"]
    start = time.time()
    with open(log_path, "w") as log:
        log.write(f"# job: {name}\n# image: {image}\n# commit: {sha}\n# started: "
                  f"{time.strftime('%Y-%m-%dT%H:%M:%SZ', time.gmtime(start))}\n")
        log.flush()
        proc = subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT)
    elapsed = time.time() - start
    if proc.returncode in (124, 137):
        subprocess.run(["podman", "rm", "-f", cname], capture_output=True)
    with open(log_path) as f:
        text = f.read()
    step_results = re.findall(r"^##\[step\] (\d+) (\S+).*?:: (.*)$", text, re.M)
    uploads = re.findall(r"^##\[upload\] (\d+) :: ", text, re.M)
    upload_notes = []
    failed = proc.returncode != 0
    for idx in uploads:
        upload = steps[int(idx)]["upload"]
        count = do_upload(src, os.path.join(args.out, "artifacts"), upload)
        upload_notes.append(f"{upload['name']}: {count} files")
        if count == 0 and upload["error"]:
            failed = True
            upload_notes[-1] += " (if-no-files-found: error -> job fails)"
    summary_src = os.path.join(job_dir, "_temp", "step_summary.md")
    if os.path.exists(summary_src):
        shutil.copy2(summary_src, os.path.join(args.out, "summaries", f"{slug}.md"))
    result.update(status="failure" if failed else "success", exit=proc.returncode,
                  minutes=round(elapsed / 60, 1), commit=sha, image=image,
                  steps=[{"idx": int(i), "outcome": o, "name": n} for i, o, n in step_results],
                  uploads=upload_notes, log=os.path.relpath(log_path, args.out))
    if not args.keep and not failed:
        shutil.rmtree(job_dir, ignore_errors=True)
    print(f"[{time.strftime('%H:%M:%S')}] {name}: {result['status']} in {result['minutes']} min",
          flush=True)
    return result


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--repo", required=True)
    parser.add_argument("--branch", required=True)
    parser.add_argument("--work", required=True, help="job workspaces")
    parser.add_argument("--out", required=True, help="logs, artifacts, results.json")
    parser.add_argument("--jobs", type=int, default=2, help="jobs run at once")
    parser.add_argument("--only", nargs="*", default=[])
    parser.add_argument("--keep", action="store_true", help="keep workspaces of passing jobs")
    args = parser.parse_args()
    args.repo, args.work, args.out = (os.path.abspath(p) for p in (args.repo, args.work, args.out))
    for sub in ("logs", "artifacts", "summaries"):
        os.makedirs(os.path.join(args.out, sub), exist_ok=True)
    os.makedirs(args.work, exist_ok=True)
    with open(os.path.join(args.repo, ".github/workflows/ci.yml")) as f:
        workflow = yaml.safe_load(f)
    entries = expand_jobs(workflow, set(args.only))
    # Longest jobs first so the two lanes finish close together.
    order = {"platformer": 0, "fedora": 1, "linux": 2, "clang": 3, "graphics": 4,
             "audio-tsan": 5, "format": 6}
    entries.sort(key=lambda e: order.get(e[0], 9))
    results = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for r in pool.map(lambda e: run_job(args, e), entries):
            results.append(r)
    with open(os.path.join(args.out, "results.json"), "w") as f:
        json.dump(results, f, indent=2)
    width = max(len(r["job"]) for r in results)
    for r in results:
        extra = r.get("reason") or f"{r.get('minutes')} min"
        print(f"{r['job']:<{width}}  {r['status']:<8}  {extra}")
    return 1 if any(r["status"] == "failure" for r in results) else 0


if __name__ == "__main__":
    sys.exit(main())
