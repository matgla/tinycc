#!/usr/bin/env python3
"""Every small control-flow graph with reads and writes of memory, compiled and compared with its meaning.

A function has an entry block and N-1 others.  A block does nothing, reads or writes the place A, or reads or writes B, where
--mode says what A and B are and where B lies over A or next to it.  It ends in a return, a jump, a branch on the next
bit of an input word, or (--switch) a switch on its next three bits.  All graphs up to N blocks are made, once per renaming of the
blocks, when every block can be reached and can reach the return.  Python runs each function on memory of bytes, for
every word that ends it in time and every place of B; tcc must give the same at each level.  So for this shape of program the
result is exhaustive up to N, not a sample.  Not covered: calls, other values and types, two places under one B in one run, a loop back
to the entry block, and a second order of the same blocks in the source.

    scripts/cfg_exhaust.py --blocks 3 [--mode all] [--switch] [--levels 0,1,2,s] [--keep DIR]
    scripts/cfg_exhaust.py --blocks 4 --mode global        the first pilot: one global
"""
import argparse
import concurrent.futures
import itertools
import os
import pathlib
import shutil
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import review_pipeline as rp  # noqa: E402

MASK = 0xffffffff
# mode: (file scope, head of the function, A, B, [(offset, width) of B for i = 0, 1, ...]); A is the word at 0, its neighbour
# the word at 4, and the function returns what it read and then both
MODES = {
    "global": ("", "", "m.a", None, [None]),
    "two": ("", "", "m.a", "m.b", [(4, 4)]),
    "globals": ("unsigned g, h;", "", "g", "h", [(4, 4)]),
    "pointer": ("unsigned g, h; unsigned *volatile tab[2] = {&g, &h};", "unsigned *p = tab[i];", "g", "*p", [(0, 4), (4, 4)]),
    "index": ("unsigned v[2];", "", "v[0]", "v[i]", [(0, 4), (4, 4)]),
    "byte": ("unsigned g, h;", "", "g", "((unsigned char *)&g)[1]", [(1, 1)]),
    "bytes": ("unsigned v[2];", "", "v[0]", "((unsigned char *)v)[i]", [(0, 1), (3, 1), (5, 1)]),
    "local": ("", "unsigned v[2] = {3, 4};", "v[0]", "v[i]", [(0, 4), (4, 4)]),
    "localbyte": ("", "unsigned v[2] = {3, 4};", "v[0]", "((unsigned char *)v)[1]", [(1, 1)]),
    "localptr": ("", "unsigned v[2] = {3, 4}; unsigned *p = v + i;", "v[0]", "*p", [(0, 4), (4, 4)]),
}
NEIGHBOUR = {"global": "m.b", "two": "m.b", "globals": "h", "pointer": "h", "byte": "h"}  # v[1] in the others
IS_LOCAL = ("local", "localbyte", "localptr")
BITS = 6
OPS = ("", "r", "w", "rw")
SWITCH = False


def graphs(n):
    """Tuples of successor tuples; n is the return, block 0 the entry, which nothing jumps to."""
    ends = [(t,) for t in range(1, n + 1)] + list(itertools.combinations(range(1, n + 1), 2))
    if SWITCH:
        ends += itertools.combinations(range(1, n + 1), 3)
    for g in itertools.product(ends, repeat=n):
        if SWITCH and not any(len(t) == 3 for t in g):
            continue
        seen, todo = {0}, [0]
        while todo:
            for t in g[todo.pop()]:
                if t < n and t not in seen:
                    seen.add(t)
                    todo.append(t)
        if len(seen) < n:
            continue
        good = {n}
        while True:
            more = {b for b in range(n) if b not in good and any(t in good for t in g[b])}
            if not more:
                break
            good |= more
        if len(good) == n + 1:
            yield g


def functions(n):
    """(graph, operations) once per renaming; the entry always reads, or there is no fact to keep."""
    perms = [(0,) + p + (n,) for p in itertools.permutations(range(1, n))]
    for g in graphs(n):
        for ops in itertools.product(OPS, repeat=n - 1):
            ops = ("r",) + ops
            if not any("w" in o or "W" in o for o in ops):
                continue
            me = (g, ops)
            for p in perms:
                ng, no = [None] * n, [None] * n
                for b in range(n):
                    ng[p[b]] = tuple(sorted(p[t] for t in g[b]))
                    no[p[b]] = ops[b]
                if (tuple(ng), tuple(no)) < me:
                    break
            else:
                yield me


def meaning(g, ops, d, place):
    """What the function returns for the word d, or None when it needs more than BITS bits."""
    n, b, s, x, used = len(g), 0, 1, 10, 0
    mem = bytearray((3).to_bytes(4, "little") + (4).to_bytes(4, "little"))
    while b < n:
        for op in ops[b]:
            at, width = (0, 4) if op in "rw" else place
            if op in "rR":
                s = (s * 5 + int.from_bytes(mem[at:at + width], "little")) & MASK
            else:
                mem[at:at + width] = (x & (256 ** width - 1)).to_bytes(width, "little")
                x += 7
        need = len(g[b]) * (len(g[b]) - 1) // 2  # 0, 1, 3 bits
        if used + need > BITS:
            return None
        b = g[b][(d >> used & ((1 << need) - 1)) % len(g[b])]
        used += need
    for at in (0, 4):
        s = (s * 5 + int.from_bytes(mem[at:at + 4], "little")) & MASK
    return s


def source(k, g, ops, mode):
    n, (_, head, place_a, place_b, _) = len(g), MODES[mode]
    text = {"r": "s = s * 5 + %s; " % place_a, "w": "%s = x; x += 7; " % place_a,
            "R": "s = s * 5 + %s; " % place_b, "W": "%s = x; x += 7; " % place_b}
    name = lambda t: "goto b%d;" % t if t < n else "goto out;"
    res = ["NI unsigned f%d(unsigned d, unsigned x, unsigned i)\n{\n  unsigned s = 1; %s" % (k, head)]
    for b in range(n):
        res.append(("b%d: " % b if b else "  ") + "".join(text[o] for o in ops[b]))
        if len(g[b]) == 3:
            res.append("  { unsigned c = d & 7; d >>= 3; switch (c) { %s } }" % " ".join(
                "%s: %s" % ("case %d" % c if c < 7 else "default", name(g[b][c % 3])) for c in range(8)))
        elif len(g[b]) == 2:
            res.append("  { unsigned c = d & 1; d >>= 1; if (c) %s %s }" % (name(g[b][1]), name(g[b][0])))
        else:
            res.append("  " + name(g[b][0]))
    return "\n".join(res) + "\nout:\n  s = s * 5 + %s;\n  return s * 5 + %s;\n}\n" % (place_a, NEIGHBOUR.get(mode, "v[1]"))


def batch(number, items, mode, levels, keep):
    """[(level, graph, operations, want, got)]"""
    job = rp.WORK / "jobs" / ("cfg%d_%s%d" % (os.getpid(), mode, number))
    job.mkdir(parents=True)
    scope, _, place_a, _, places = MODES[mode]
    text = ["#include <stdio.h>\n#define NI __attribute__((noinline))\nstruct { unsigned a, b; } m;\n%s\n" % scope]
    calls, want, words = [], [], (1 << BITS) // 32
    for k, (g, ops) in enumerate(items):
        text.append(source(k, g, ops, mode))
        mask, h = 0, 0
        ends = [d for d in range(1 << BITS) if meaning(g, ops, d, places[0]) is not None]  # the same for every place
        for d in ends:
            mask |= 1 << d
        for place in places:
            for d in ends:
                h = (h * 31 + meaning(g, ops, d, place)) & MASK
        want.append(h)
        calls.append("  {f%d, {%s}}," % (k, ", ".join("0x%xu" % (mask >> 32 * w & MASK) for w in range(words))))
    index = [p[0] // p[1] if p else 0 for p in places]
    reset = "" if mode in IS_LOCAL else "%s = 3; %s = 4; " % (place_a, NEIGHBOUR.get(mode, "v[1]"))
    text.append("""static const struct { unsigned (*f)(unsigned, unsigned, unsigned); unsigned m[%d]; } t[] = {
%s
};
static const unsigned at[] = {%s};
int main(void)
{
  for (unsigned k = 0; k < sizeof t / sizeof *t; k++) {
    unsigned sum = 0;
    for (unsigned i = 0; i < sizeof at / sizeof *at; i++)
      for (unsigned d = 0; d < %d; d++)
        if (t[k].m[d >> 5] >> (d & 31) & 1) { %ssum = sum * 31 + t[k].f(d, 10, at[i]); }
    printf("%%u\\n", sum);
  }
  return 0;
}
""" % (words, "\n".join(calls), ", ".join(map(str, index)), 1 << BITS, reset))
    src = job / "cfg.c"
    src.write_text("".join(text))
    bad = []
    for level in levels:
        got, err = rp.tcc_run(src, job, level)
        lines = got[1].split() if isinstance(got, tuple) else []
        if len(lines) != len(items):
            bad.append((level, None, None, "%d lines" % len(items), "%r %s" % (got[0], err[-300:])))
            continue
        bad += [(level, g, ops, w, v) for (g, ops), w, v in zip(items, want, lines) if str(w) != v]
    if bad and keep:
        shutil.copy(src, keep / ("%s%d.c" % (mode, number)))
    shutil.rmtree(job, ignore_errors=True)
    return bad


def one_mode(mode, args):
    """True when a function is wrong."""
    global OPS
    OPS = ("", "r", "w", "rw") if mode == "global" else ("", "r", "w", "R", "W") + (("rw", "rW") if args.pairs else ())
    items = [f for n in range(2, args.blocks + 1) for f in functions(n)]
    parts = [items[i:i + args.batch] for i in range(0, len(items), args.batch)]
    levels = args.levels.split(",")
    with concurrent.futures.ThreadPoolExecutor(rp.JOBS) as pool:
        bad = [b for r in pool.map(lambda p: batch(p[0], p[1], mode, levels, args.keep), enumerate(parts)) for b in r]
    print("%-9s %6d functions, wrong: %s" % (mode, len(items), ", ".join(
        "-O%s %d" % (level, sum(b[0] == level and b[1] is not None for b in bad)) for level in levels)), flush=True)
    for b in [b for b in bad if b[1] is None][:3]:
        print("  no result at -O%s: want %s, got %s" % (b[0], b[3], b[4]))
    wrong = {(b[1], b[2]): b for b in reversed(bad) if b[1]}
    for g, ops in sorted(wrong, key=lambda f: (len(f[0]), sum(map(len, f[0])), sum(map(len, f[1]))))[:args.show]:
        print("-O%s, blocks %s, operations %s\n%s" % (wrong[g, ops][0], g, ops, source(0, g, ops, mode)))
    return bool(bad)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--blocks", type=int, default=3)
    ap.add_argument("--mode", default="all", help="all, or some of: " + ",".join(MODES))
    ap.add_argument("--switch", action="store_true", help="only graphs with a switch, which take 9 bits")
    ap.add_argument("--pairs", action="store_true", help="blocks that read A and then write A or B too")
    ap.add_argument("--levels", default="0,1,2,s")
    ap.add_argument("--batch", type=int, default=200)
    ap.add_argument("--show", type=int, default=1, help="wrong functions to print for each mode")
    ap.add_argument("--keep", type=pathlib.Path, help="directory for the files with a wrong function")
    args = ap.parse_args()
    if "TCC_REVIEW_SCOPE" not in os.environ:
        os.environ["TCC_REVIEW_SCOPE"] = "1"
        os.execvp("systemd-run", ["systemd-run", "--user", "--scope", "--quiet", "-p", "MemoryMax=10G", "-p", "MemorySwapMax=0",
                                  sys.executable, *sys.argv])
    if args.keep:
        args.keep.mkdir(parents=True, exist_ok=True)
    global SWITCH, BITS
    SWITCH, BITS = args.switch, 9 if args.switch else 6
    modes = list(MODES) if args.mode == "all" else args.mode.split(",")
    sys.exit(any([one_mode(m, args) for m in modes]))


if __name__ == "__main__":
    main()
