#!/usr/bin/env python3
"""Byte-identity guard for the ARM cross: compile every tests/ir_tests/*.c with
the IR tests' flags at several -O levels and hash the objects.

  scripts/corpus_identity.py --store base.json      # before a change
  scripts/corpus_identity.py --check base.json      # after: lists differences

A change that must not touch ARM codegen (e.g. making the IR target-width
aware for x86_64) has to leave every hash unchanged.  A file that fails to
compile hashes its exit status, so a new failure is a difference too.
"""
import argparse
import hashlib
import json
import shutil
import re
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

TOP = Path(__file__).resolve().parent.parent
IR = TOP / "tests" / "ir_tests"
LEVELS = ["-O0", "-O1", "-O2", "-Os"]


def flags(top):
    inc = IR
    return [
        "-ccompat", "-nostdlib", "-fvisibility=hidden", "-mcpu=cortex-m33",
        "-mthumb", "-mfloat-abi=soft", "-ffunction-sections",
        f"-isystem{inc}/libc_includes", f"-isystem{inc}/libc_imports",
        f"-isystem{inc}/libc_includes/newlib", "-isystem/usr/arm-none-eabi/include",
        f"-isystem{top}/include", f"-B{top}", "-fno-pic", "-mno-sb-relative-got",
    ]


MODULE_RE = re.compile(r"^\s*(export\s+)?module\s+\w+", re.M)


def one(compiler, base, src, level, tmp):
    # A directory per compile, the yasc module interfaces in one per level
    # (modules_first): in a single shared directory whether
    # yasc_module_main.c found shapes.ymi depended on the thread schedule.
    d = Path(tmp) / f"{src.stem}{level}"
    d.mkdir()
    out = d / f"{src.stem}{level}.o"
    mods = Path(tmp) / f"modules{level}"
    r = subprocess.run([compiler, *base, f"-fmodule-dir={mods}", level, "-c", str(src), "-o", str(out)],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                       cwd=IR, timeout=300)
    if r.returncode != 0 or not out.exists():
        return f"{src.name}{level}", f"rc={r.returncode}"
    h = hashlib.sha256(out.read_bytes()).hexdigest()
    out.unlink()
    return f"{src.name}{level}", h


def modules_first(compiler, base, modules, levels, tmp):
    """The files declaring a yasc module, before everything else, until no
    more compile: a module importing another (shapes imports geom) needs that
    one's interface written first."""
    got = {}
    for lv in levels:
        (Path(tmp) / f"modules{lv}").mkdir()
        todo = list(modules)
        while todo:
            left = []
            for s in todo:
                shutil.rmtree(Path(tmp) / f"{s.stem}{lv}", ignore_errors=True)
                k, v = one(compiler, base, s, lv, tmp)
                got[k] = v
                if v.startswith("rc="):
                    left.append(s)
            if len(left) == len(todo):
                break
            todo = left
    return got


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    g = ap.add_mutually_exclusive_group(required=True)
    g.add_argument("--store", metavar="FILE")
    g.add_argument("--check", metavar="FILE")
    ap.add_argument("--compiler", default=str(TOP / "armv8m-tcc"))
    ap.add_argument("--levels", default=",".join(LEVELS))
    ap.add_argument("-j", type=int, default=os.cpu_count())
    a = ap.parse_args()

    base = flags(TOP)
    levels = a.levels.split(",")
    srcs = sorted(IR.glob("*.c"))
    modules = [s for s in srcs if MODULE_RE.search(s.read_text(errors="replace"))]
    with tempfile.TemporaryDirectory() as tmp, ThreadPoolExecutor(a.j) as ex:
        got = modules_first(a.compiler, base, modules, levels, tmp)
        rest = [s for s in srcs if s not in modules]
        futs = [ex.submit(one, a.compiler, base, s, lv, tmp) for s in rest for lv in levels]
        got.update(f.result() for f in futs)

    if a.store:
        Path(a.store).write_text(json.dumps(got, indent=0, sort_keys=True))
        bad = sum(1 for v in got.values() if v.startswith("rc="))
        print(f"stored {len(got)} compiles ({bad} fail to compile) in {a.store}")
        return 0

    want = json.loads(Path(a.check).read_text())
    diff = sorted(k for k in set(want) | set(got) if want.get(k) != got.get(k))
    for k in diff:
        print(f"DIFF {k}: {want.get(k, 'missing')[:12]} -> {got.get(k, 'missing')[:12]}")
    print(f"{len(got)} compiles, {len(diff)} differ")
    return 1 if diff else 0


if __name__ == "__main__":
    sys.exit(main())
