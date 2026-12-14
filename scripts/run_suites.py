#!/usr/bin/env python3
"""Run make targets side by side; print each one's output the moment it ends.

    run_suites.py [--make MAKE] [--assume-built T ...] -- TARGET...

make -Otarget groups the output the same way but says nothing until a target
ends, so a 30 s suite looked like a stall.  Here every target's output goes to
a buffer and is printed whole when that target ends, followed by a line with its
time and verdict; while targets run, a line every HEARTBEAT seconds names them.
At the end a summary table: per target its verdict, time and result lines
(pytest's "N passed, M failed", the unit runners' counts, the x86 gate's
baseline comparison), then every failing test by name -- also those a target
accepted (the x86 gate passes when a failure is not a regression against its
baseline), which otherwise scrolled away far above.  The exit status is
non-zero if any target failed.

Each target runs in its own `make TARGET`, with `-o T` for every
--assume-built T: the caller builds the shared prerequisites (the compiler,
the runtime libraries, ...) once before, and the parallel makes must not each
rebuild them -- the generators and library relinks write the same files.
"""
import argparse
import os
import re
import selectors
import subprocess
import sys
import time

HEARTBEAT = 10.0

_ANSI = re.compile(rb"\x1b\[[0-9;]*[A-Za-z]")
# Result lines worth repeating in the summary.
_RESULT = re.compile(
    r"^=*\s*(\d+ (passed|failed|error|errors|skipped|deselected)\b.* in [0-9.]+s)\s*=*$"
    r"|^(=== Results: .*===)$"
    r"|^(\d+ tests, \d+ asserts, (\d+) failed tests, (\d+) failed asserts)$"
    r"|^(baseline: .*)$")
_FAILED = re.compile(r"^(FAILED|ERROR) (\S+)")


def _digest(text):
    """(result lines, failing test names, failure count) of a target's output."""
    results, failing, nfail = [], [], 0
    for line in text.splitlines():
        line = line.strip()
        m = _RESULT.match(line)
        if m:
            if m.group(4):  # unit runner: only the failing ones, the rest are noise
                if int(m.group(5)) or int(m.group(6)):
                    results.append(m.group(4))
                    nfail += int(m.group(5))
                continue
            results.append(next(g for g in (m.group(1), m.group(3), m.group(7)) if g))
            f = re.search(r"(\d+) (failed|errors?)\b", m.group(1) or "")
            if f:
                nfail += int(f.group(1))
            continue
        m = _FAILED.match(line)
        if m and m.group(2) not in failing:
            failing.append(m.group(2))
    return results, failing, max(nfail, len(failing))


def _summary(jobs, order, total):
    out = ["", "============ summary " + "=" * 50]
    width = max(len(t) for t in order)
    for t in order:
        j = jobs[t]
        results, failing, nfail = _digest(j["text"])
        if j["rc"]:
            verdict = "FAILED"
        elif nfail:
            verdict = "ok, %d failing (accepted)" % nfail
        else:
            verdict = "ok"
        out.append(f"{t:<{width}}  {j['dt']:5.1f}s  {verdict}")
        for r in results:
            out.append(f"{'':<{width}}          {r}")
        for f in failing:
            out.append(f"{'':<{width}}          FAILED {f}")
    bad = [t for t in order if jobs[t]["rc"]]
    out.append(f"{len(order) - len(bad)}/{len(order)} ok in {total:.1f}s"
               + (f"; FAILED: {' '.join(bad)}" if bad else ""))
    return "\n".join(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--make", default=os.environ.get("MAKE", "make"))
    ap.add_argument("--assume-built", action="append", default=[], metavar="T")
    ap.add_argument("targets", nargs="+")
    a = ap.parse_args()

    base = [a.make, "--no-print-directory"] + [f"-o{t}" for t in a.assume_built]
    sel = selectors.DefaultSelector()
    jobs = {}
    t0 = time.monotonic()
    for t in a.targets:
        # close_fds=False: a make jobserver handed down through fds stays usable.
        p = subprocess.Popen(base + [t], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                             stdin=subprocess.DEVNULL, close_fds=False)
        os.set_blocking(p.stdout.fileno(), False)
        jobs[t] = {"proc": p, "out": bytearray(), "start": time.monotonic()}
        sel.register(p.stdout, selectors.EVENT_READ, t)
    print(f"------------ started side by side: {' '.join(a.targets)} ------------", flush=True)

    failed = []
    open_streams = len(jobs)
    last_note = time.monotonic()
    while open_streams:
        for key, _ in sel.select(timeout=1.0):
            t = key.data
            j = jobs[t]
            chunk = os.read(key.fileobj.fileno(), 65536)
            if chunk:
                j["out"] += chunk
                continue
            sel.unregister(key.fileobj)
            key.fileobj.close()
            open_streams -= 1
            rc = j["proc"].wait()
            dt = time.monotonic() - j["start"]
            j["rc"], j["dt"] = rc, dt
            j["text"] = _ANSI.sub(b"", bytes(j["out"])).decode("utf-8", "replace")
            out = sys.stdout.buffer
            out.write(bytes(j["out"]))
            if j["out"] and not j["out"].endswith(b"\n"):
                out.write(b"\n")
            nfail = _digest(j["text"])[2]
            verdict = (f"FAILED (exit {rc})" if rc
                       else f"ok, {nfail} failing (accepted)" if nfail else "ok")
            out.write(f"------------ {t}: {verdict} in {dt:.1f}s ------------\n".encode())
            out.flush()
            if rc:
                failed.append(t)
            last_note = time.monotonic()
        now = time.monotonic()
        if open_streams and now - last_note >= HEARTBEAT:
            running = [t for t, j in jobs.items() if j["proc"].poll() is None]
            if running:
                print(f"... {now - t0:.0f}s, still running: {' '.join(running)}", flush=True)
            last_note = now

    print(_summary(jobs, a.targets, time.monotonic() - t0), flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
