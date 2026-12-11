# The end-of-TU garbage collection erases a block-scope `static` marked `used`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `tccgen_compile`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`gc_unreferenced_statics` takes its `used` roots from `global_stack` only. A function's static local is no longer
there at the end of the unit, so `__attribute__((used))` on it is ignored and the unreferenced object is erased.
The usual victim is a linker-set registration made inside a function.

## Reproducer
`out/d2.c`:
```c
#include <stdio.h>
extern const int __start_myset[], __stop_myset[];
void reg(int v)
{
  static const int entry __attribute__((section("myset"), used)) = 7;
  (void)v;
}
int main(void)
{
  const int *volatile b = __start_myset, *volatile e = __stop_myset;
  const int *p;
  int n = 0, s = 0;
  reg(1);
  for (p = b; p != e; p++) { n++; s += *p; }
  printf("%d %d\n", n, s);
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan), tcc -O0 | `1 7` |
| tcc -O1, -O2, -Os | `0 0` |

Judge verdict `hit` (the judged file also declares an unused `static int dead;`); the program as shown, without it, gives `1 7` at -O0 and `0 0` at -O1/-O2 under `tcc_run` on QEMU. In the object of `out/d2.c`, `entry` is `*ABS*`, size 0, at -O1 and in `myset` at -O0 and at -O1 with `-fno-drop-unused-statics`. In the object of the sister program
`out/d1.c`, `entry` is `*ABS*`, size 0, at -O1/-O2; with `-fno-drop-unused-statics` it stays in `myset`.

## Root cause
Pass: end-of-TU GC (`-fdrop-unused-statics`), called from `tccgen_compile` (`source/frontend/gen/core/state.c:395`).
`source/frontend/gen/inline/emit.c:1370`, `gc_unreferenced_statics`:
`for (Sym *g = global_stack; ...) if (g->a.used ...)`.

Missing condition: every local symbol whose declaration says `used` is a root, block-scope statics included.

## Regression lock
None.

## Likely fix
Record `used` where the object is defined (a per-ELF-symbol mark or a list filled by the initializer allocation) and
root from that, not from the surviving `Sym`s. Fix together with `late-reopt-duplicates-static-local.md`: with the
root restored, a re-compiled function would keep both copies.

**Fix complexity:** M
