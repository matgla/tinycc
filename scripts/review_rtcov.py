#!/usr/bin/env python3
"""review_rtcov.py SRC JOB LIBFILE...: which lines of the runtime (lib/) a review program runs, on the target.

USER 2026-12-06: the judge's coverage is the compiler's gcov, so it never saw the runtime.  The runtime is target code
(much of it under #ifdef __arm__), so it is measured on the target:
  - each LIBFILE is built by arm-none-eabi-gcc -O0 --coverage -fprofile-info-section=gcov_info, the rest of the
    ARMv8-M runtime (lib/Makefile OBJ-armv8m and lib/fp/soft) by arm-none-eabi-gcc -O2, so that a call goes through our
    runtime as in a tcc program (__aeabi_uldivmod is armeabi_divmod.S, which calls armeabi.c); a file gcc cannot build
    (alloca.S) is left out and named in "error";
  - the program by arm-none-eabi-gcc -O0, its main renamed __review_main (objcopy);
  - review_gcovdump.c supplies main: it runs the program, then writes the .gcda files through newlib's stdio, which is
    semihosting: the files land in JOB on the host (the board exits by semihosting and runs no destructors);
  - linked like tests/fuzz/fuzz_harness.py's gcc reference (boot.S, linker_script.ld, newlib, rdimon), the runtime
    objects first and --allow-multiple-definition, so that our helpers win over libgcc's of the same name;
  - run under QEMU mps2-an505, then arm-none-eabi-gcov.
Prints one JSON object: {"ok", "stdout", "error", "gcov": [gcov json documents]}.  ROOT is TCC_REVIEW_ROOT or the tree
this script is in; the harness and the runtime sources are ROOT's."""
import json, os, pathlib, subprocess, sys

HERE = pathlib.Path(__file__).resolve().parent
ROOT = pathlib.Path(os.environ.get("TCC_REVIEW_ROOT") or HERE.parent).resolve()
sys.path[:0] = [str(ROOT / "tests/fuzz"), str(ROOT / "tests/ir_tests")]
# lib/Makefile OBJ-armv8m, then lib/fp/soft/Makefile SRCS
RUNTIME = ["lib/" + f for f in ("libtcc1.c alloca.S armeabi.c armeabi_divmod.S va_list.c builtin.c arm_string.S arm_mem.S "
                                "arm_copystub.S armv8m_atomic.S yasc.c fortify_printf.c ssp.c ubsan.c").split()] + \
          ["lib/fp/soft/" + f for f in ("fadd.c fmul.c fdiv.c fcmp.c dadd.c dmul.c ddiv.c dconv.c dcmp.c conv.c conv64.c "
                                        "divc3.c fp16.c bf16.c f2d_stub.S fcmp_asm.S dcmp_asm.S").split()]


def asm_trace(elf, job, asm):
    """the lines of the assembly runtime files (asm: {lib path: object}) that ran: the program runs once under QEMU with
    one instruction per translation block and -d exec, filtered to the address ranges of the files' functions, so the
    log holds the address of every instruction of them that ran; addr2line maps addresses to lines of the .S file.
    (ok, stdout, error, [gcov-like json documents: files/functions/lines, as arm-none-eabi-gcov --json-format gives])"""
    def nm(f):
        r = subprocess.run(["arm-none-eabi-nm", "-n", "-S", "--defined-only", str(f)], capture_output=True, text=True)
        return [l.split() for l in r.stdout.splitlines()]
    text = [(int(x[0], 16) & ~1, x[-1], int(x[1], 16) if len(x) == 4 else None) for x in nm(elf)
            if x[-2] in "tTwW" and not x[-1].startswith(("$", ".L"))]
    funcs = {}   # lib -> [(name, lo, hi)]
    for lib, o in asm.items():
        mine = {x[-1] for x in nm(o) if x[-2] in "tTwW" and not x[-1].startswith(("$", ".L"))}
        for i, (a, name, size) in enumerate(text):
            if name not in mine: continue
            hi = a + size if size else next((b for b, _, _ in text[i + 1:] if b > a), a + 4)
            funcs.setdefault(lib, []).append((name, a, hi))
    ranges = [(a, hi) for fs in funcs.values() for _, a, hi in fs]
    if not ranges: return False, "", "no function of %s in the program" % ", ".join(asm), []
    log = job / "exec.rt.log"
    cmd = ["qemu-system-arm", "-machine", "mps2-an505", "-nographic", "-semihosting", "-accel", "tcg,one-insn-per-tb=on",
           "-kernel", str(elf), "-d", "exec,nochain", "-D", str(log),
           "-dfilter", ",".join("0x%x+0x%x" % (a, hi - a) for a, hi in ranges)]
    try:
        r = subprocess.run(cmd, capture_output=True, timeout=120, cwd=job, stdin=subprocess.DEVNULL)
        ok, stdout, err = r.returncode == 0, r.stdout.decode(errors="replace").replace("\r", ""), ""
    except subprocess.TimeoutExpired:
        ok, stdout, err = False, "", "timeout under the instruction trace"
    ran = set()
    if log.exists():
        with open(log, errors="replace") as f:
            for l in f:
                i = l.find("[")
                if i >= 0:
                    try: ran.add(int(l[i + 1:].split("/")[1], 16))
                    except (IndexError, ValueError): pass
        log.unlink()
    docs = []
    for lib, fs in funcs.items():
        addrs = []
        for _, a, hi in fs:
            d = subprocess.run(["arm-none-eabi-objdump", "-d", "--start-address=0x%x" % a, "--stop-address=0x%x" % hi,
                                str(elf)], capture_output=True, text=True).stdout
            addrs += [int(m, 16) for m in __import__("re").findall(r"(?m)^\s*([0-9a-f]+):\t", d)]
        where = subprocess.run(["arm-none-eabi-addr2line", "-e", str(elf), *("0x%x" % a for a in addrs)],
                               capture_output=True, text=True).stdout.split()
        line_of = {}
        for a, w in zip(addrs, where):
            p, _, n = w.rpartition(":")
            if os.path.basename(p) == os.path.basename(lib) and n.split()[0].isdigit(): line_of[a] = int(n.split()[0])
        count = {}
        for a, n in line_of.items(): count[n] = count.get(n, 0) + (a in ran)
        F = []
        for name, a, hi in fs:
            ls = [line_of[x] for x in addrs if a <= x < hi and x in line_of]
            if ls: F.append({"name": name, "start_line": min(ls), "end_line": max(ls),
                             "execution_count": int(any(a <= x < hi for x in ran))})
        docs.append({"files": [{"file": str(ROOT / lib), "functions": F,
                                "lines": [{"line_number": n, "count": c} for n, c in sorted(count.items())]}]})
    return ok, stdout, err, docs


def main(src, job, libs):
    import fuzz_harness as fh
    job = pathlib.Path(job); job.mkdir(parents=True, exist_ok=True)
    G, A = fh.GCC, list(fh.GCC_ABI_FLAGS)
    out = {"ok": False, "stdout": "", "error": "", "gcov": []}

    def cc(args, what):
        r = subprocess.run([G, *A, *map(str, args)], capture_output=True, text=True, cwd=ROOT)
        if r.returncode: raise RuntimeError("%s: %s" % (what, r.stderr.strip()[-600:]))

    try:
        objs, asm = [], {}
        for lib in libs:
            o = job / (pathlib.Path(lib).stem + ".rt.o")
            if lib.endswith(".S"):   # gcov does not count assembly: its instructions are traced under QEMU instead
                cc(["-O0", "-g", "-w", "-DTCC_ATOMICS_PLAIN", "-I", ROOT / "include", "-I", ROOT / "lib", "-I",
                    (ROOT / lib).parent, "-c", ROOT / lib, "-o", o], "building " + lib)
                objs.append(o); asm[lib] = o
                continue
            cc(["-O0", "--coverage", "-fprofile-info-section=gcov_info", "-w", "-I", ROOT / "include", "-I", ROOT / "lib",
                "-I", (ROOT / lib).parent, "-c", ROOT / lib, "-o", o], "building " + lib)
            objs.append(o)
        rest = []
        for lib in RUNTIME:
            if lib in libs: continue
            o = job / (lib.replace("/", "_") + ".o")
            try:
                cc(["-O2", "-w", "-DTCC_ATOMICS_PLAIN", "-I", ROOT / "include", "-I", ROOT / "lib", "-I", (ROOT / lib).parent,
                    "-c", ROOT / lib, "-o", o], lib)
                rest.append(o)
            except RuntimeError:
                out["error"] += "left out: %s; " % lib
        # an archive, as libtcc1.a is for a tcc program: only the members a call needs come in (ssp.c wants clock_gettime);
        # it comes before libgcc, so __aeabi_uldivmod and the like are ours
        ar = job / "libruntime.rt.a"
        if rest: subprocess.run(["arm-none-eabi-ar", "rcs", str(ar)] + [str(o) for o in rest], check=True)
        prog = job / "prog.rt.o"
        # -fno-inline-atomics: a tcc program calls __atomic_* in the runtime, gcc would inline them and never get there
        cc(["-O0", "-w", "-fno-inline-atomics", "-c", src, "-o", prog], "building the program")
        subprocess.run(["arm-none-eabi-objcopy", "--redefine-sym", "main=__review_main", str(prog)], check=True)
        dump = job / "gcovdump.rt.o"
        cc(["-O0", "-c", HERE / "review_gcovdump.c", "-o", dump], "building review_gcovdump.c")
        rt = fh._gcc_runtime(); boot = fh._boot_obj(job); L, N = fh.LIBGLOSS_DIR, fh.NEWLIB_DIR
        gcov = subprocess.run([G, *A, "-print-file-name=libgcov.a"], capture_output=True, text=True).stdout.strip()
        elf = job / "prog.rt.elf"
        cc(["-nostdlib", "-Wl,--allow-multiple-definition", *objs, prog, dump, boot, rt["crti"], L / "rdimon-crt0.o",
            rt["crtend"], rt["crtn"], *([ar] if rest else []), "-o", elf, "-Wl,--start-group", N / "libc.a", L / "librdimon.a", N / "libm.a", gcov,
            rt["libgcc"], "-Wl,--end-group", "-T", fh.MACHINE_DIR / "linker_script.ld"], "linking")
        if asm:
            ok, stdout, err, docs = asm_trace(elf, job, asm)
            out.update(ok=ok, stdout=stdout, error=out["error"] + err); out["gcov"] += docs
        else:
            res = fh._run_elf(elf, "rtcov")
            out.update(ok=bool(res.ok), stdout=res.stdout or "", error=out["error"] + (res.error or ""))
        for o in objs:
            if o in asm.values(): continue
            gcda = o.with_suffix(".gcda")
            if not gcda.exists(): out["error"] += " no %s" % gcda.name; continue
            r = subprocess.run(["arm-none-eabi-gcov", "--json-format", "--stdout", gcda.name], cwd=job,
                               capture_output=True, text=True)
            out["gcov"] += [json.loads(d) for d in r.stdout.splitlines() if d.strip()]
    except Exception as e:
        out["error"] = str(e)
    print(json.dumps(out))


if __name__ == "__main__":
    if len(sys.argv) < 4: print(__doc__); sys.exit(2)
    main(sys.argv[1], sys.argv[2], sys.argv[3:])
