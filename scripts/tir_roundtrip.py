#!/usr/bin/env python3
"""Write every function of a corpus as textual IR (TCC_IR_SAVE) and compile it back: is the code the same?

    scripts/tir_roundtrip.py [-O 2] [-j JOBS] [--keep DIR] [--list] FILE_OR_DIR...

For each source and level: compile it with TCC_IR_SAVE, compile each written function file, and compare the
function's disassembly in the two objects.  A function is
    same       the same instructions
    differs    other instructions (what the loader or the writer does not carry, or what the C unit
               knows that the declarations in the file do not say: a callee's body, a static's value)
    rejected   the IR file does not compile
    unwritten  the writer said it could not write all of it
    dropped    the C unit has no code of its own for it (inlined everywhere, unused)
Exit code 1 when a file is rejected.  --keep DIR keeps the files of every function that is not the same."""
import argparse
import collections
import concurrent.futures
import os
import pathlib
import re
import resource
import shutil
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
OBJDUMP = shutil.which("arm-none-eabi-objdump") or "objdump"


def relocs(obj):
    """section index -> {offset: "TYPE symbol"}, an offset into a section or anonymous data aside"""
    p = subprocess.run(["readelf", "-rW", obj], capture_output=True, text=True, errors="replace")
    out, cur = {}, None
    names = {}
    q = subprocess.run(["readelf", "-SW", obj], capture_output=True, text=True, errors="replace")
    for line in q.stdout.splitlines():
        m = re.match(r"^\s*\[\s*(\d+)\]\s+(\S+)", line)
        if m:
            names[m.group(2)] = int(m.group(1))
    for line in p.stdout.splitlines():
        m = re.match(r"^Relocation section '\.rel(?:a)?(\S+)'", line)
        if m:
            cur = out.setdefault(names.get(m.group(1)), {})
            continue
        m = re.match(r"^([0-9a-f]+)\s+[0-9a-f]+\s+(R_ARM_\w+)\s+[0-9a-f]+\s+(\S+)", line)
        if m and cur is not None:
            sym = re.sub(r"^L\.\d+", "L.", m.group(3))
            cur[int(m.group(1), 16)] = m.group(2) + " " + sym
        elif cur is not None:
            m = re.match(r"^([0-9a-f]+)\s+[0-9a-f]+\s+(R_ARM_\w+)\s*$", line)
            if m:
                cur[int(m.group(1), 16)] = m.group(2)
    return out


def symbols(obj):
    """function name -> (section index, value, size)"""
    p = subprocess.run(["readelf", "-sW", obj], capture_output=True, text=True, errors="replace")
    out = {}
    for line in p.stdout.splitlines():
        f = line.split()
        if len(f) >= 8 and f[3] == "FUNC" and f[6].isdigit():
            out[f[7]] = (int(f[6]), int(f[1], 16) & ~1, int(f[2], 0))
    return out


def functions(obj):
    """name -> its instructions, each with the relocation at it: no addresses, no raw bytes"""
    syms, rels = symbols(obj), relocs(obj)
    p = subprocess.run([OBJDUMP, "-d", "--no-show-raw-insn", obj], capture_output=True, text=True, errors="replace")
    out, cur, base, sec = {}, None, 0, None
    for line in p.stdout.splitlines():
        m = re.match(r"^([0-9a-f]+) <([^>]+)>:$", line)
        if m:
            name = m.group(2)
            cur = out.setdefault(name, []) if name in syms else None
            if cur is not None:
                sec, base, size = syms[name]
            continue
        m = re.match(r"^\s*([0-9a-f]+):\s*(.*)$", line)
        if cur is None or not m:
            continue
        off, text = int(m.group(1), 16), re.sub(r"\s+", " ", m.group(2).strip())
        op = text.split(" ", 1)[0]
        if op.startswith("bl"):  # an unrelocated call shows the nearest symbol: the relocation says the callee
            text = op
        else:  # a branch target as an offset into the function
            text = re.sub(r"\b[0-9a-f]+ <[^>]*>", lambda t: "<+%x>" % (int(t.group(0).split()[0], 16) - base), text)
            text = re.sub(r"@ \(<[^>]*>\)", "", text).strip()
        cur.append((off, text, sec, base + size))
    for name, lines in out.items():  # each instruction with the relocations in its bytes
        res = []
        for i, (off, text, sec, fend) in enumerate(lines):
            end = min(lines[i + 1][0] if i + 1 < len(lines) else off + 4, fend)
            r = rels.get(sec, {})
            hit = [r[o] for o in range(off, end) if o in r]
            res.append(text + ("  ; " + ", ".join(hit) if hit else ""))
        lines[:] = res
    for lines in out.values():  # the alignment after the function: what follows it decides
        while lines and lines[-1] in ("nop", "..."):
            lines.pop()
    return out


def limit(tcc, mem):
    """No address-space limit for an ASan compiler: it reserves terabytes."""
    if b"__asan_init" in pathlib.Path(tcc).read_bytes():
        return None
    return lambda: resource.setrlimit(resource.RLIMIT_AS, (mem << 20, mem << 20))


def run(job):
    src, opt, args = job
    res = []
    with tempfile.TemporaryDirectory() as tmp:
        save = pathlib.Path(tmp) / "save"
        # each function in its own section: where it sits in .text changes alignment padding and encodings
        base = [str(args.tcc), "-B" + str(ROOT), "-w", "-ccompat", "-ffunction-sections", "-O" + opt] + args.flag
        env = dict(os.environ, TCC_IR_SAVE=str(save))
        try:
            p = subprocess.run(base + ["-c", str(src), "-o", tmp + "/a.o"], env=env, capture_output=True, text=True,
                               errors="replace", timeout=args.timeout, preexec_fn=limit(args.tcc, args.mem))
        except subprocess.TimeoutExpired:
            return src, opt, [("(file)", "timeout", "")]
        if p.returncode != 0 or not save.is_dir():
            return src, opt, []  # the C file itself does not compile, or has no function
        unwritten = set(re.findall(r"^tir: (\S+): \d+ things", p.stderr, re.M))
        orig = functions(tmp + "/a.o")
        env = dict(os.environ)
        env.pop("TCC_IR_SAVE", None)
        for f in sorted(save.glob("*.c")):
            name = f.stem
            obj = tmp + "/" + name + ".o"
            try:
                q = subprocess.run(base + ["-c", str(f), "-o", obj], env=env, capture_output=True, text=True,
                                   errors="replace", timeout=args.timeout, preexec_fn=limit(args.tcc, args.mem))
            except subprocess.TimeoutExpired:
                res.append((name, "rejected", "timeout"))
                continue
            if q.returncode != 0:
                kind, detail = "rejected", q.stderr.strip().splitlines()[0] if q.stderr.strip() else "?"
            elif name in unwritten:
                kind, detail = "unwritten", ""
            else:
                got = functions(obj).get(name)
                kind = "dropped" if name not in orig else "same" if got == orig[name] else "differs"
                detail = ""
            res.append((name, kind, detail))
            if kind != "same" and args.keep:
                d = args.keep / (src.stem + "-O" + opt)
                d.mkdir(parents=True, exist_ok=True)
                shutil.copy(f, d / f.name)
                if kind != "rejected":
                    (d / (name + ".diff")).write_text("\n".join(
                        line for line in __import__("difflib").unified_diff(orig.get(name, []), functions(obj).get(name, []),
                                                                            "C", "IR", lineterm="")))
    return src, opt, res


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("paths", nargs="+", type=pathlib.Path)
    ap.add_argument("-O", default="2", help="levels")
    ap.add_argument("-j", type=int, default=min(8, os.cpu_count() // 2))
    ap.add_argument("--tcc", type=pathlib.Path, default=ROOT / "armv8m-tcc")
    ap.add_argument("--timeout", type=int, default=120)
    ap.add_argument("--mem", type=int, default=768, help="MiB of address space for one compile")
    ap.add_argument("--flag", action="append", default=[], help="one more compiler argument")
    ap.add_argument("--keep", type=pathlib.Path, help="keep the files of the functions that are not the same")
    ap.add_argument("--list", action="store_true", help="list every function that is not the same")
    args = ap.parse_args()
    files = []
    for p in args.paths:
        files += sorted(p.rglob("*.c")) if p.is_dir() else [p]
    jobs = [(f, o, args) for f in files for o in args.O.split(",")]
    count, why = collections.Counter(), collections.Counter()
    with concurrent.futures.ThreadPoolExecutor(args.j) as ex:
        for src, opt, res in ex.map(run, jobs):
            for name, kind, detail in res:
                count[kind] += 1
                if kind == "rejected":
                    why[re.sub(r"^[^:]*:\d+: ", "", detail)[:100]] += 1
                if args.list and kind != "same":
                    print(f"{kind:9} {src} -O{opt} {name} {detail}")
    total = sum(count.values())
    print(" ".join(f"{k} {count[k]}" for k in ("same", "differs", "dropped", "unwritten", "rejected", "timeout") if count[k]),
          f"of {total} functions")
    for w, n in why.most_common(15):
        print(f"  {n:5} {w}")
    return 1 if count["rejected"] else 0


if __name__ == "__main__":
    sys.exit(main())
