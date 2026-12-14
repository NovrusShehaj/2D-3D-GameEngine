#!/usr/bin/env python3
"""Run the jobs of .github/workflows/ci.yml locally (ADR 0012).

While hosted GitHub Actions are unavailable this is the CI gate of record: a
release candidate needs two complete green runs of it on the candidate commit
(docs/development.md#ci-gates).

Every job (and matrix entry) runs on a fresh clone of the commit under test:

* `runs-on: ubuntu-24.04` jobs run in a fresh podman (or docker) container of
  scripts/ci_local.Containerfile, a digest-pinned Ubuntu 24.04 with the hosted
  runner's preinstalled build tools; `container:` jobs use their own image.
  Both need a Linux host.
* `runs-on: windows-*` jobs run directly on the host when it is Windows
  (Visual Studio 2022; vcpkg, CMake, PowerShell 7, git and Python 3 with
  PyYAML on PATH; VCPKG_INSTALLATION_ROOT set to the vcpkg root); elsewhere
  they are reported as not run.
* The designated-GPU job runs directly on the host when
  `--var ENGINE_GL_RUNNER=...` is given (the host is then the designated
  graphics machine and needs the build dependencies and a display); without it
  the job is skipped, as on GitHub.

Steps' `run:` scripts are used verbatim with `${{ matrix.* }}` substituted,
under GitHub's step rules: default shell `bash -e {0}` (pwsh on Windows);
`shell: bash` is `bash --noprofile --norc -eo pipefail {0}`; `shell: pwsh`
runs with $ErrorActionPreference = 'stop' and returns the last exit code;
GITHUB_ENV lines carry into later steps; job `env` applies; after a failed
step later steps are skipped unless `if: always()`; `matrix.*` conditions are
evaluated; the job timeout applies. actions/checkout is the clone;
actions/upload-artifact copies the listed paths into the output folder and
fails when `if-no-files-found: error` matches nothing.

`--self-test` checks those rules with a built-in workflow on both executors.

From the repository root (commit first: the clone tests committed state):
  python3 scripts/ci_local.py --self-test
  python3 scripts/ci_local.py --out build/ci-local/run-1
  python3 scripts/ci_local.py --out build/ci-local/run-2
  python3 scripts/ci_local.py --only "graphics (designated GL host)" \\
      --var 'ENGINE_GL_RUNNER=["self-hosted","linux","gl"]' --out build/ci-local/gpu-1
"""
import argparse
import concurrent.futures
import glob
import json
import os
import pathlib
import platform
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time

import yaml

ROOT = pathlib.Path(__file__).resolve().parent.parent
CONTAINERFILE = ROOT / "scripts" / "ci_local.Containerfile"
IMAGE = "localhost/engine-ci/ubuntu-24.04:1"
CONTAINER_WORKSPACE = "/__w/2D-3D-GameEngine/2D-3D-GameEngine"
CONTAINER_TEMP = "/__w/_temp"
IS_WINDOWS = os.name == "nt"
EXPR = re.compile(r"\$\{\{\s*(.*?)\s*\}\}")
# Longest jobs first so parallel lanes finish close together.
ORDER = ["platformer", "fedora", "linux", "clang", "graphics", "audio-tsan", "windows",
         "designated-graphics", "format"]

SELF_TEST_WORKFLOW = """
jobs:
  probe:
    name: probe (${{ matrix.mode }})
    runs-on: ubuntu-24.04
    timeout-minutes: 5
    env:
      JOB_LEVEL: "yes"
    strategy:
      matrix:
        include:
          - mode: A
    steps:
      - uses: actions/checkout@v4
      - name: set env
        shell: bash
        run: echo "CARRIED=from-env-file" >> "$GITHUB_ENV"
      - name: env visible
        shell: bash
        run: |
          echo "CARRIED=$CARRIED JOB_LEVEL=$JOB_LEVEL MODE=${{ matrix.mode }}"
          test "$CARRIED" = from-env-file && test "$JOB_LEVEL" = yes
          test "${{ matrix.mode }}" = A && test "$(git rev-parse HEAD)" = "$GITHUB_SHA"
          test -d "$HOME" && test -w "$HOME"
      - name: matrix condition false
        if: matrix.mode == 'B'
        run: exit 1
      - name: default shell has no pipefail
        run: false | true
      - name: shell bash has pipefail
        shell: bash
        run: false | true
      - name: skipped after failure
        run: echo SHOULD-NOT-RUN
      - name: always runs
        if: always()
        run: echo ALWAYS-RAN
      - name: upload with no files fails
        if: always()
        uses: actions/upload-artifact@v4
        with:
          name: none
          path: does-not-exist/*
          if-no-files-found: error
"""
SELF_TEST_EXPECTED = ["success", "success", "success", "skipped", "success", "failure",
                      "skipped", "success", "failure"]


def substitute(text, matrix):
    def repl(match):
        m = re.fullmatch(r"matrix\.(\w+)", match.group(1))
        if not m:
            raise ValueError(f"unsupported expression: {match.group(1)}")
        return str(matrix[m.group(1)])

    return EXPR.sub(repl, text)


def step_kind(step, matrix):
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


def plan_steps(job, matrix):
    steps = []
    for step in job["steps"]:
        uses = step.get("uses", "")
        entry = {"name": substitute(step.get("name", uses or "run"), matrix),
                 "kind": step_kind(step, matrix)}
        if uses.startswith("actions/checkout@"):
            entry.update(type="checkout", name="Checkout (fresh clone of the commit)")
        elif uses.startswith("actions/upload-artifact@"):
            w = step["with"]
            entry.update(type="upload", artifact=substitute(w["name"], matrix),
                         paths=[substitute(p, matrix).strip()
                                for p in str(w["path"]).splitlines() if p.strip()],
                         required=w.get("if-no-files-found", "warn") == "error")
        elif "run" in step:
            entry.update(type="run", run=substitute(step["run"], matrix),
                         shell=step.get("shell", "default"))
        else:
            raise ValueError(f"unsupported step: {step}")
        steps.append(entry)
    return steps


def choose_executor(job, args):
    """Return (executor, image_or_reason)."""
    cond = job.get("if")
    if cond is not None:
        if "vars.ENGINE_GL_RUNNER" not in str(cond):
            raise ValueError(f"unsupported job condition: {cond}")
        # The rest of the condition excludes fork pull requests; local runs are
        # of the maintainer's own commits.
        if not args.vars.get("ENGINE_GL_RUNNER"):
            return None, "skipped: vars.ENGINE_GL_RUNNER is unset (as on GitHub)"
        return "host", ""
    if args.executor:
        return args.executor, IMAGE
    if "container" in job:
        if IS_WINDOWS:
            return None, "not run: container jobs run on the Linux host"
        image = str(job["container"])
        return "container", image if "/" in image else f"docker.io/library/{image}"
    runs_on = str(job["runs-on"])
    if runs_on == "ubuntu-24.04":
        if IS_WINDOWS:
            return None, "not run: ubuntu-24.04 jobs run on the Linux host"
        return "container", IMAGE
    if runs_on.startswith("windows-"):
        if IS_WINDOWS:
            return "host", ""
        return None, f"not run: {runs_on} needs a Windows host"
    return None, f"not run: no local executor for runs-on {runs_on}"


def shell_argv(shell, script, windows):
    if shell == "default":
        shell = "pwsh" if windows else "bash-e"
    if shell == "bash":
        return ["bash", "--noprofile", "--norc", "-eo", "pipefail", script]
    if shell == "bash-e":
        return ["bash", "-e", script]
    if shell == "pwsh":
        return ["pwsh", "-NoProfile", "-NonInteractive", "-Command",
                ". '{}'".format(script.replace("'", "''"))]
    raise ValueError(f"unsupported shell: {shell}")


def write_script(temp, index, step, windows):
    shell = step["shell"]
    if shell == "default":
        shell = "pwsh" if windows else "bash"
    if shell == "pwsh":
        body = ("$ErrorActionPreference = 'stop'\n" + step["run"] +
                "\nif ((Test-Path -LiteralPath variable:\\LASTEXITCODE)) { exit $LASTEXITCODE }\n")
        name = f"step-{index}.ps1"
    else:
        body = step["run"]
        name = f"step-{index}.sh"
    path = temp / name
    path.write_text(body, encoding="utf-8", newline="\n")
    return name


def read_github_env(path):
    values = {}
    if not path.exists():
        return values
    for line in path.read_text(encoding="utf-8").splitlines():
        if not line.strip():
            continue
        if "<<" in line.split("=", 1)[0]:
            raise ValueError("multi-line GITHUB_ENV values are not supported")
        key, _, value = line.partition("=")
        values[key] = value
    return values


class Container:
    def __init__(self, engine, image, name, src, temp):
        self.engine, self.image, self.name = engine, image, name
        self.src, self.temp = src, temp
        self.workspace, self.temp_path, self.windows = CONTAINER_WORKSPACE, CONTAINER_TEMP, False

    def remove(self):
        quick = ["-t", "0"] if self.engine == "podman" else []
        subprocess.run([self.engine, "rm", "-f"] + quick + [self.name], capture_output=True)

    def start(self, log):
        self.remove()
        # GitHub mounts a writable /github/home (HOME) into container jobs.
        home = self.temp.parent / "_github_home"
        home.mkdir(exist_ok=True)
        subprocess.run([self.engine, "run", "-d", "--rm", "--name", self.name, "--pull=never",
                        "-v", f"{self.src}:{self.workspace}:Z", "-v", f"{self.temp}:{self.temp_path}:Z",
                        "-v", f"{home}:/github/home:Z", "-w", self.workspace, self.image,
                        "tail", "-f", "/dev/null"],
                       check=True, stdout=subprocess.DEVNULL, stderr=log)

    def env(self, base):
        return dict(base, HOME="/github/home")

    def run(self, argv, env, timeout, log):
        cmd = [self.engine, "exec", "-w", self.workspace]
        cmd += [f"--env={k}={v}" for k, v in env.items()]
        cmd += [self.name] + argv
        return subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT, timeout=timeout).returncode

    def stop(self):
        self.remove()


class Host:
    def __init__(self, src, temp):
        self.workspace, self.temp_path = str(src), str(temp)
        self.windows = IS_WINDOWS

    def start(self, log):
        pass

    def env(self, base):
        return dict(os.environ, **base)

    def run(self, argv, env, timeout, log):
        kwargs = {"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP} if IS_WINDOWS else \
            {"start_new_session": True}
        proc = subprocess.Popen(argv, cwd=self.workspace, env=env, stdout=log,
                                stderr=subprocess.STDOUT, **kwargs)
        try:
            return proc.wait(timeout=timeout)
        except subprocess.TimeoutExpired:
            if IS_WINDOWS:
                subprocess.run(["taskkill", "/T", "/F", "/PID", str(proc.pid)], capture_output=True)
            else:
                os.killpg(proc.pid, signal.SIGKILL)
            proc.wait()
            raise

    def stop(self):
        pass


def clone(repo, sha, dest):
    subprocess.run(["git", "init", "-q", str(dest)], check=True)
    subprocess.run(["git", "-C", str(dest), "fetch", "-q", "--depth", "1",
                    pathlib.Path(repo).as_uri(), sha], check=True)
    subprocess.run(["git", "-C", str(dest), "checkout", "-q", "--detach", "FETCH_HEAD"], check=True)


def copy_artifacts(src, dest_root, step):
    count = 0
    for pattern in step["paths"]:
        for path in glob.glob(os.path.join(str(src), pattern), recursive=True):
            if os.path.isfile(path):
                target = dest_root / step["artifact"] / os.path.relpath(path, str(src))
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(path, target)
                count += 1
    return count


def run_job(args, job_id, name, job, matrix):
    slug = re.sub(r"[^A-Za-z0-9]+", "-", name).strip("-").lower()
    result = {"job": name, "id": job_id}
    executor_kind, detail = choose_executor(job, args)
    if executor_kind is None:
        result.update(status="skipped" if detail.startswith("skipped") else "not run", reason=detail)
        return result
    steps = plan_steps(job, matrix)
    job_dir = args.work / slug
    if job_dir.exists():
        shutil.rmtree(job_dir)
    src, temp = job_dir / "src", job_dir / "_temp"
    temp.mkdir(parents=True)
    clone(args.repo, args.sha, src)
    log_path = args.out / "logs" / f"{slug}.log"
    if executor_kind == "container":
        executor = Container(args.engine, detail, f"ci-local-{slug}", src, temp)
        runner_name = f"local {args.engine} {detail.rsplit('/', 1)[-1]}"
    else:
        executor = Host(src, temp)
        runner_name = f"local host {platform.system()} {platform.release()}"
    base = {"CI": "true", "GITHUB_ACTIONS": "true", "GITHUB_SHA": args.sha,
            "GITHUB_WORKSPACE": executor.workspace, "GITHUB_EVENT_NAME": "workflow_dispatch",
            "RUNNER_TEMP": executor.temp_path, "RUNNER_NAME": runner_name,
            "RUNNER_OS": "Windows" if executor.windows else "Linux",
            "GITHUB_ENV": f"{executor.temp_path}/github_env",
            "GITHUB_STEP_SUMMARY": f"{executor.temp_path}/step_summary.md"}
    base.update({k: str(v) for k, v in (job.get("env") or {}).items()})
    (temp / "github_env").write_text("")
    (temp / "step_summary.md").write_text("")
    deadline = time.time() + 60 * int(job.get("timeout-minutes", 360))
    started = time.time()
    failed, timed_out, outcomes = False, False, []
    with open(log_path, "w", encoding="utf-8") as log:
        log.write(f"# job: {name}\n# executor: {executor_kind} {detail}\n# commit: {args.sha}\n"
                  f"# started: {time.strftime('%Y-%m-%dT%H:%M:%SZ', time.gmtime(started))}\n")
        log.flush()
        try:
            executor.start(log)
            for index, step in enumerate(steps):
                run_it = step["kind"] == "always" or (step["kind"] == "success" and not failed)
                if timed_out or step["kind"] == "never" or not run_it:
                    outcome = "skipped"
                elif step["type"] == "checkout":
                    outcome = "success"
                elif step["type"] == "upload":
                    count = copy_artifacts(src, args.out / "artifacts", step)
                    log.write(f"upload {step['artifact']}: {count} files\n")
                    outcome = "failure" if count == 0 and step["required"] else "success"
                else:
                    script = write_script(temp, index, step, executor.windows)
                    env = executor.env(dict(base, **read_github_env(temp / "github_env")))
                    argv = shell_argv(step["shell"], f"{executor.temp_path}/{script}",
                                      executor.windows)
                    log.write(f"##[group] {index} :: {step['name']}\n")
                    log.flush()
                    step_start = time.time()
                    try:
                        code = executor.run(argv, env, max(1, deadline - time.time()), log)
                        outcome = "success" if code == 0 else "failure"
                    except subprocess.TimeoutExpired:
                        code, outcome, timed_out = "timeout", "failure", True
                    log.write(f"##[step] {index} {outcome} rc={code} "
                              f"({round(time.time() - step_start)}s) :: {step['name']}\n")
                if step["type"] != "run" or outcome == "skipped":
                    log.write(f"##[step] {index} {outcome} :: {step['name']}\n")
                log.flush()
                failed = failed or outcome == "failure"
                outcomes.append({"index": index, "name": step["name"], "outcome": outcome})
        finally:
            executor.stop()
    summary = temp / "step_summary.md"
    if summary.exists():
        shutil.copy2(summary, args.out / "summaries" / f"{slug}.md")
    result.update(status="failure" if failed else "success", executor=executor_kind,
                  image=detail or None, minutes=round((time.time() - started) / 60, 1),
                  timed_out=timed_out, steps=outcomes, log=f"logs/{slug}.log")
    if not failed and not args.keep:
        shutil.rmtree(job_dir, ignore_errors=True)
    print(f"[{time.strftime('%H:%M:%S')}] {name}: {result['status']} ({result['minutes']} min)",
          flush=True)
    return result


def ensure_image(engine):
    if subprocess.run([engine, "image", "exists", IMAGE]).returncode == 0:
        return
    print(f"building {IMAGE} from {CONTAINERFILE.relative_to(ROOT)}", flush=True)
    with tempfile.TemporaryDirectory() as context:
        subprocess.run([engine, "build", "--pull=never", "-t", IMAGE, "-f", str(CONTAINERFILE),
                        context], check=True)


def image_id(engine, image):
    out = subprocess.run([engine, "image", "inspect", "--format", "{{.Id}}", image],
                         capture_output=True, text=True)
    return out.stdout.strip() or None


def run_workflow(args, workflow, label):
    entries = []
    for job_id, job in workflow["jobs"].items():
        for matrix in job.get("strategy", {}).get("matrix", {}).get("include") or [{}]:
            name = substitute(str(job.get("name", job_id)), matrix)
            if args.only and job_id not in args.only and name not in args.only:
                continue
            entries.append((job_id, name, job, matrix))
    entries.sort(key=lambda e: ORDER.index(e[0]) if e[0] in ORDER else len(ORDER))
    needs_container = any(choose_executor(e[2], args)[0] == "container" for e in entries)
    if needs_container:
        ensure_image(args.engine)
    started = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        results = list(pool.map(lambda e: run_job(args, *e), entries))
    record = {"workflow": label, "commit": args.sha, "started": started,
              "host": f"{platform.system()} {platform.release()} {platform.machine()}",
              "engine": args.engine if needs_container else None,
              "runner_image": IMAGE if needs_container else None,
              "runner_image_id": image_id(args.engine, IMAGE) if needs_container else None,
              "vars": sorted(args.vars), "jobs": results}
    (args.out / "results.json").write_text(json.dumps(record, indent=2) + "\n")
    width = max(len(r["job"]) for r in results)
    for r in results:
        print(f"{r['job']:<{width}}  {r['status']:<8}  {r.get('reason') or str(r['minutes']) + ' min'}")
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--ref", default="HEAD", help="commit to test (default HEAD)")
    parser.add_argument("--out", default="build/ci-local/run", help="logs, artifacts, results.json")
    parser.add_argument("--work", default="build/ci-local/ws", help="job workspaces")
    parser.add_argument("--workflow", default=".github/workflows/ci.yml")
    parser.add_argument("--jobs", type=int, default=2, help="jobs run at once (default 2)")
    parser.add_argument("--only", nargs="*", default=[], help="job ids or names to run")
    parser.add_argument("--var", action="append", default=[], help="repository variable K=V")
    parser.add_argument("--engine", default="podman", choices=["podman", "docker"])
    parser.add_argument("--keep", action="store_true", help="keep workspaces of passing jobs")
    parser.add_argument("--self-test", action="store_true", help="check the runner's step rules")
    args = parser.parse_args()
    args.repo = ROOT
    args.vars = dict(v.split("=", 1) for v in args.var)
    args.executor = None
    args.sha = subprocess.run(["git", "-C", str(ROOT), "rev-parse", "--verify", f"{args.ref}^{{commit}}"],
                              capture_output=True, text=True, check=True).stdout.strip()
    if args.ref == "HEAD" and subprocess.run(["git", "-C", str(ROOT), "status", "--porcelain"],
                                             capture_output=True, text=True).stdout.strip():
        print("note: uncommitted changes are not part of the tested commit", file=sys.stderr)
    args.out, args.work = (pathlib.Path(p).resolve() for p in (args.out, args.work))
    for sub in ("logs", "artifacts", "summaries"):
        (args.out / sub).mkdir(parents=True, exist_ok=True)
    args.work.mkdir(parents=True, exist_ok=True)

    if args.self_test:
        if IS_WINDOWS:
            sys.exit("--self-test runs on Linux (bash steps)")
        workflow = yaml.safe_load(SELF_TEST_WORKFLOW)
        ok = True
        for executor in ("container", "host"):
            args.executor = executor
            base_out = args.out
            args.out = base_out / executor
            for sub in ("logs", "artifacts", "summaries"):
                (args.out / sub).mkdir(parents=True, exist_ok=True)
            result = run_workflow(args, workflow, "self-test")[0]
            got = [s["outcome"] for s in result["steps"]]
            passed = got == SELF_TEST_EXPECTED and result["status"] == "failure"
            print(f"self-test {executor}: {'pass' if passed else 'FAIL'} {got}")
            ok = ok and passed
            args.out = base_out
        sys.exit(0 if ok else 1)

    with open(ROOT / args.workflow, encoding="utf-8") as f:
        workflow = yaml.safe_load(f)
    results = run_workflow(args, workflow, args.workflow)
    sys.exit(1 if any(r["status"] == "failure" for r in results) else 0)


if __name__ == "__main__":
    main()
