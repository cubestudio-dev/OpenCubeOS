#!/usr/bin/env python3
"""Four-component build proof for Open Cube OS (0 error, 0 warning).

Runs, from the repository root given on the command line:

  1. `make all` after removing the whole build directory (every object is
     compiled afresh, nothing comes from the compile cache);
  2. forced relinks of ocbl-bios, ocse-elf and ocire-kernel (the final
     artefacts are removed first).

Each make output is kept COMPLETE in <evidence-dir>/four-component-<step>.log.txt
(never tailed; the `.txt` suffix keeps the file trackable - `*.log` is
git-ignored); the numbers in the summary come from counting
`error:|warning:` over the complete logs.  A non-zero make exit is
reported, never hidden.

Usage: four_component_build.py <repo-root> <evidence-dir> <summary-name>
"""
import datetime
import os
import re
import subprocess
import sys


def run(step, cmd, cwd, log_path, removes):
    for path in removes:
        full = os.path.join(cwd, path)
        if os.path.exists(full):
            os.remove(full)
    env = dict(os.environ)
    env["OC_CACHE_OFF"] = "1"
    with open(log_path, "w", encoding="utf-8", errors="replace") as log:
        log.write("# cwd: %s\n# $ %s\n" % (cwd, " ".join(cmd)))
        log.flush()
        proc = subprocess.run(cmd, cwd=cwd, env=env, stdout=log,
                              stderr=subprocess.STDOUT)
        log.write("\n# make-exit=%d\n" % proc.returncode)
    text = open(log_path, encoding="utf-8", errors="replace").read()
    errors = len(re.findall(r"error:", text))
    warnings = len(re.findall(r"warning:", text))
    return proc.returncode, errors, warnings, text


def main():
    if len(sys.argv) != 4:
        print(__doc__)
        return 2
    repo = os.path.abspath(sys.argv[1])
    evidence = os.path.abspath(sys.argv[2])
    summary_name = sys.argv[3]          # file name inside <evidence-dir>
    os.makedirs(evidence, exist_ok=True)
    commit = subprocess.run(["git", "-C", repo, "rev-parse", "HEAD"],
                            capture_output=True, text=True).stdout.strip()
    dirty = subprocess.run(["git", "-C", repo, "status", "--porcelain"],
                           capture_output=True, text=True).stdout
    count = subprocess.run(["git", "-C", repo, "rev-list", "--count", "HEAD"],
                            capture_output=True, text=True).stdout.strip()

    subprocess.run(["rm", "-rf", os.path.join(repo, "build")], check=True)
    steps = [
        ("all", ["make", "all"], ["build/ocbl/ocbl_bios.bin",
                                  "build/ocbl/stage1_mbr.bin",
                                  "build/ocse/ocse.elf", "build/ocire/ocire.elf"]),
        ("ocbl-bios", ["make", "ocbl-bios"], ["build/ocbl/core.elf",
                                              "build/ocbl/ocbl_bios.bin",
                                              "build/ocbl/stage1_mbr.bin"]),
        ("ocse-elf", ["make", "ocse-elf"], ["build/ocse/ocse.elf"]),
        ("ocire-kernel", ["make", "ocire-kernel"], ["build/ocire/ocire.elf"]),
    ]
    out = ["四组件 0 error 0 warning 实证",
           "captured_at: %s" % datetime.datetime.now().astimezone().isoformat(),
           "commit: %s (git rev-list --count HEAD = %s, worktree %s)" % (
               commit, count, "clean" if not dirty else "dirty (uncommitted WP changes)"),
           ""]
    bad = 0
    for index, (name, cmd, removes) in enumerate(steps):
        log = os.path.join(evidence, "four-component-%s.log.txt" % name)
        rc, errors, warnings, text = run(name, cmd, repo, log, removes)
        bad += (rc != 0) + (errors != 0) + (warnings != 0)
        title = "===== target: %s%s =====" % (
            name, "" if index == 0 else " (forced relink, artefact removed first)")
        tail = [l for l in text.split("\n") if l.strip()][-8:]
        out += [title, "$ %s" % " ".join(cmd), "make exit: %d" % rc,
                "error count: %d" % errors, "warning count: %d" % warnings,
                "log: %s (%d lines)" % (os.path.basename(log),
                                         text.count("\n")), "--- tail ---"]
        out += tail
        out += [""]
        print(out[-9], "| exit", rc, "| errors", errors, "| warnings", warnings,
              flush=True)
    out += ["===== 结论 =====",
            "四组件 (all / ocbl-bios / ocse-elf / ocire-kernel) 的完整日志见同目录 four-component-*.log.txt；",
            "判定: %s" % ("每个 make exit 0 且 error:|warning: 计数均为 0"
                          if not bad else
                          "存在 exit 非 0 或 error/warning 非 0 的目标，见上方各项数字"),
            ""]
    with open(os.path.join(evidence, summary_name), "w", encoding="utf-8") as f:
        f.write("\n".join(out))
    print("\n".join(out[-3:]), flush=True)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
