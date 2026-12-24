#!/usr/bin/env python3
"""What each optimizer pass is worth: compile a corpus with one
TCC_DISABLE_PASS value at a time and compare the allocated section bytes.

  scripts/pass_ablation.py propagation/known_bits late_cleanup/dse
  scripts/pass_ablation.py --files propagation/known_bits     # the files that move most
  scripts/pass_ablation.py --compiler ./new-tcc --against ./old-tcc   # two compilers

A knob is what TCC_DISABLE_PASS takes: a pass, a group, or group/pass; join
several with '+' to switch them off together.  Positive means the pass saves
bytes.  A knob whose objects are all identical is reported as "idle".
"""
import argparse
import hashlib
import os
import re
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from corpus_identity import IR, MODULE_RE, TOP, flags

TORTURE = TOP / "tests/gcctestsuite/gcc-testsuite/gcc/testsuite/gcc.c-torture"


def alloc_bytes(data):
    """Bytes of SHF_ALLOC sections that are in the file (code and data, no .bss)."""
    shoff, = struct.unpack_from("<I", data, 32)
    entsize, num = struct.unpack_from("<HH", data, 46)
    total = 0
    for i in range(num):
        _, typ, fl, _, _, size = struct.unpack_from("<IIIIII", data, shoff + i * entsize)
        if fl & 2 and typ != 8:
            total += size
    return total


def one(cc, base, src, level, knob, tmp):
    fd, out = tempfile.mkstemp(suffix=".o", dir=tmp)
    os.close(fd)
    env = {k: v for k, v in os.environ.items() if k != "TCC_DISABLE_PASS"}
    if knob:
        env["TCC_DISABLE_PASS"] = knob.replace("+", ",")
    try:
        r = subprocess.run([cc, *base, "-w", level, "-c", str(src), "-o", out], env=env, cwd=src.parent,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=120)
        if r.returncode:
            return None, f"rc={r.returncode}"
        data = Path(out).read_bytes()
        return alloc_bytes(data), hashlib.sha256(data).hexdigest()
    except subprocess.TimeoutExpired:
        return None, "timeout"
    finally:
        os.unlink(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("knobs", nargs="*")
    ap.add_argument("--compiler", default=str(TOP / "armv8m-tcc"))
    ap.add_argument("--against", help="reference compiler; default: --compiler with nothing disabled")
    ap.add_argument("--levels", default="-O1,-O2,-Os")
    ap.add_argument("--every", type=int, default=1, help="use every Nth file")
    ap.add_argument("--files", action="store_true", help="list the files that change most")
    ap.add_argument("-j", type=int, default=max(1, (os.cpu_count() or 2) - 4))
    a = ap.parse_args()

    cc = str(Path(a.compiler).resolve())
    ref = str(Path(a.against).resolve()) if a.against else cc
    srcs = [s for s in sorted(IR.glob("*.c")) if not MODULE_RE.search(s.read_text(errors="replace"))]
    srcs += sorted(TORTURE.rglob("*.c"))
    srcs = srcs[::a.every]
    levels = a.levels.split(",")
    jobs = [(s, lv) for s in srcs for lv in levels]
    knobs = a.knobs or ([""] if a.against else [])
    if not knobs:
        ap.error("no knob given")
    base = flags(TOP)

    with tempfile.TemporaryDirectory() as tmp, ThreadPoolExecutor(a.j) as ex:
        run = lambda c, k: list(ex.map(lambda j: one(c, base, j[0], j[1], k, tmp), jobs))
        want = run(ref, "")
        ok = sum(1 for n, _ in want if n is not None)
        print(f"{len(srcs)} files, {ok}/{len(jobs)} compile; reference "
              + " ".join(f"{lv} {sum(n for (s, l), (n, _) in zip(jobs, want) if l == lv and n is not None)}" for lv in levels))
        print(f"{'disabled':44s}" + "".join(f"{lv:>9s}" for lv in levels) + "   objects differing, worse/better, status changes")
        for k in knobs:
            got = run(cc, k)
            delta = dict.fromkeys(levels, 0)
            differ = worse = better = 0
            status, moves = [], []
            for (s, lv), (n0, h0), (n1, h1) in zip(jobs, want, got):
                if h0 == h1:
                    continue
                differ += 1
                if n0 is None or n1 is None:
                    status.append(f"{s.name}{lv}: {h0[:9]} -> {h1[:9]}")
                    continue
                d = n1 - n0
                delta[lv] += d
                worse += d > 0
                better += d < 0
                moves.append((d, f"{s.name}{lv}"))
            print(f"{k or '(compiler)':44s}" + "".join(f"{delta[lv]:+9d}" for lv in levels)
                  + (f"   {differ} {worse}/{better} {len(status)}" if differ else "   idle"), flush=True)
            for x in status[:5]:
                print("    " + x)
            if a.files:
                moves.sort()
                for d, n in moves[:12] + moves[-12:]:
                    if d:
                        print(f"    {d:+6d} {n}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
