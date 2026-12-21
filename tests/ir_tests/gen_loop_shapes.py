#!/usr/bin/env python3
"""Random programs made of loops, for the passes that move, copy or rotate them.

    gen_loop_shapes.py SEED [FUNCTIONS] > out.c

Each function is one loop nest put together from the choices that matter to a loop pass: the counter's type and step, the
form (for, while, guarded do-while, endless with a break), what the header tests, early exits, several latches, invariant
values and loads with a store that may alias them, and which values are read after the loop.  main() runs every function for
trip counts 0, 1, 2 and more and prints a hash of all it computed.  The programs have no undefined behaviour, so any gcc
gives the expected output.  loop_shapes_s*.c here come from it; docs/tasks uses it with other seeds."""
import random
import sys

HEAD = """/* generated: gen_loop_shapes.py %d %d */
#include <stdio.h>
struct S { int lim; int *p; unsigned mul; short h; };
int A[32], B[32];
unsigned char C[32];
int G;
unsigned long long W;
__attribute__((noinline)) int touch(int x) { G += x & 3; return x ^ G; }
__attribute__((noinline)) unsigned mix(unsigned h, unsigned v) { return (h ^ v) * 16777619u + (h >> 13); }
"""

COUNTERS = ("int", "unsigned", "short", "unsigned char", "long long", "ptr")


class Gen:
    def __init__(self, seed):
        self.r = random.Random(seed)

    def expr(self, i):
        """an unsigned value; `i` is the counter as an int expression"""
        r = self.r
        return "(%s)" % r.choice([
            "(unsigned)%s" % i, "(unsigned)a[%s & 15]" % i, "(unsigned)b[(%s + %d) & 15]" % (i, r.randrange(16)),
            "k * %du + 3u" % r.randrange(3, 99), "(unsigned)s->lim", "(unsigned)*s->p", "s->mul ^ (unsigned)%s" % i,
            "(unsigned)G", "(unsigned)C[%s & 31]" % i, "(unsigned)s->h * (unsigned)%s" % i, "(h >> %d)" % r.randrange(1, 9),
            "(unsigned)last", "(unsigned)(W >> %d)" % r.randrange(0, 40)])

    def cond(self, i):
        r = self.r
        return r.choice(["(%s & %d) == %d" % (self.expr(i), 7, r.randrange(8)), "%s > %du" % (self.expr(i), r.randrange(40)),
                         "a[%s & 15] < b[%s & 15]" % (i, i), "((%s) %% 5u) == %du" % (self.expr(i), r.randrange(5))])

    def stmt(self, i, depth, cont):
        r = self.r
        k = r.randrange(13 if depth else 11)
        if k <= 2: return ["h = mix(h, %s);" % self.expr(i)]
        if k == 3: return ["h += %s;" % self.expr(i)]
        if k == 4: return ["b[(%s + %d) & 15] = (int)(%s & 0xffffu);" % (i, r.randrange(16), self.expr(i))]
        if k == 5: return ["last = (int)(%s & 0x7fffu);" % self.expr(i)]
        if k == 6: return ["if (%s) %s" % (self.cond(i), cont)]
        if k == 7: return ["if (%s) break;" % self.cond(i)]
        if k == 8: return [r.choice(["G = (int)(%s & 0xffu);", "*s->p = (int)(%s & 0xffu);", "W += (unsigned long long)%s << 7;",
                                     "C[%s & 31] = (unsigned char)h;"]) % self.expr(i)]
        if k == 9: return ["h ^= (unsigned)touch((int)(%s & 0xffu));" % self.expr(i)]
        if k == 10:
            return ["if (%s) h += %s; else last ^= (int)(%s & 0xffu);" % (self.cond(i), self.expr(i), self.expr(i))]
        if k == 11:
            return ["switch (%s & 3) { case 0: h += 5; break; case 1: h ^= %s; break; case 2: last++; break; default: h = mix(h, k); }"
                    % (i, self.expr(i))]
        return self.loop(depth - 1)

    def loop(self, depth):
        r, d = self.r, depth
        v, ty = "i%d" % d, r.choice(COUNTERS)
        n = r.choice(["n", "n", "n", "%d" % r.randrange(1, 9), "(n & 7)", "s->lim"])
        step = r.choice([1, 1, 1, 2, 3])
        if ty == "ptr":
            decl, i = "int *%s = a, *e%d = a + (%s);" % (v, d, n), "(int)(%s - a)" % v
            test, inc, step = "%s %s e%d" % (v, r.choice(["<", "!="]), d), "%s++;" % v, 1
            use = ["h = mix(h, (unsigned)*%s);" % v]
        elif r.random() < 0.25:   # counts down; the test is signed, so an unsigned counter stops at zero itself
            decl, i = "%s %s = (%s)(%s);" % (ty, v, ty, n), "(int)%s" % v
            test, inc, step, use = "%s > 0" % v, "%s--;" % v, 1, []
        else:
            op = "!=" if step == 1 and r.random() < 0.3 else "<"
            decl, i = "%s %s = 0;" % (ty, v), "(int)%s" % v
            test, inc, use = "%s %s (%s)(%s)" % (v, op, ty, n), "%s += %d;" % (v, step), []
        if "s->lim" in n:   # nothing in the body writes lim, but the compiler has to find that out
            pass
        test2 = r.choice([test] * 4 + ["%s && !(%s)" % (test, self.cond(i)), "%s && touch(%s & 7) != %d" % (test, i, r.randrange(9))])
        form = r.randrange(4)
        cont = "continue;" if form == 0 else "{ %s continue; }" % inc
        body = list(use)
        for _ in range(r.randrange(1, 5)): body += self.stmt(i, depth, cont)
        if form == 0: out = ["for (; %s; %s) {" % (test2, inc[:-1])] + ["  " + x for x in body] + ["}"]
        elif form == 1: out = ["while (%s) {" % test2] + ["  " + x for x in body + [inc]] + ["}"]
        elif form == 2:   # `continue` in a do-while goes to the test
            out = ["if (%s) do {" % test] + ["  " + x for x in body + [inc]] + ["} while (%s);" % test2]
        else: out = ["for (;;) {", "  if (!(%s)) break;" % test2] + ["  " + x for x in body + [inc]] + ["}"]
        if r.random() < 0.6: out.append("h = mix(h, (unsigned)%s);" % i)
        return ["{ " + decl] + ["  " + x for x in out] + ["}"]

    def program(self, seed, count):
        out = [HEAD % (seed, count)]
        for f in range(count):
            out.append("__attribute__((noinline)) unsigned f%d(int *a, int *b, struct S *s, int n, unsigned k)\n{" % f)
            out.append("  unsigned h = k; int last = -1;")
            out += ["  " + x for x in self.loop(self.r.randrange(3))]
            out.append("  return mix(h, (unsigned)last);\n}")
        out.append("static unsigned (*const F[])(int *, int *, struct S *, int, unsigned) = {%s};"
                   % ", ".join("f%d" % f for f in range(count)))
        out.append("""static const signed char N[] = {0, 1, 2, 3, 7, 16};
int main(void)
{
  for (unsigned f = 0; f < sizeof F / sizeof *F; f++) {
    unsigned t = 2166136261u;
    for (unsigned v = 0; v < sizeof N; v++)
      for (int alias = 0; alias < 2; alias++) {
        for (int i = 0; i < 32; i++) { A[i] = i * 37 % 23 - 5; B[i] = i * 11 % 17; C[i] = (unsigned char)(i * 29); }
        G = 5; W = 0x123456789abcull;
        struct S s = {N[v] & 7, alias ? &B[3] : &A[20], 0x9e3779b9u, (short)-7};
        t = mix(t, F[f](A, alias ? A : B, &s, N[v], v * 77u + 1u));
        for (int i = 0; i < 32; i++) t = mix(t, (unsigned)(A[i] + 3 * B[i] + 7 * C[i]));
        t = mix(t, (unsigned)G + (unsigned)W);
      }
    printf("f%u %08x\\n", f, t);
  }
  return 0;
}""")
        return "\n".join(out) + "\n"


if __name__ == "__main__":
    seed = int(sys.argv[1])
    count = int(sys.argv[2]) if len(sys.argv) > 2 else 24
    sys.stdout.write(Gen(seed).program(seed, count))
