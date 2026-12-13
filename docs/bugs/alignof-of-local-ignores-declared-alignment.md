# `__alignof__(x)` of a local declared `_Alignas(16)` gives the type's alignment (1), not 16

**Status:** open · **Severity:** correctness (wrong code at every level) · **Found:** 2026-12-07 (Sonnet review of `parse_btype_body`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`__alignof__` of an expression takes the declared alignment only from `vtop[1].sym` when the popped value has
VT_SYM, i.e. a global or static. A local has no VT_SYM, so its `_Alignas` / `aligned` attribute is ignored and
the type's alignment is returned. GCC and clang return the declared alignment for both.

## Reproducer
```c
#include <stdio.h>
_Alignas(16) char g;
int main(void) { _Alignas(16) char a = 0; printf("%d %d\n", (int)__alignof__(g), (int)__alignof__(a)); return a; }
```

| | output |
|---|---|
| gcc, clang | `16 16` |
| tcc -O0, -O1, -O2, -Os | `16 1` |

Run on QEMU (mps2-an505, `tcc_run`). Seen first in the pack's `out/c.c` (judge verdict `o0`), first two lines.
Related, not reduced here: the local itself is not placed 16-aligned either (`&a & 15` is 4 at -O0, 12 at -O1 for
`char x; _Alignas(16) char a; char y;`); the nrvo-overaligned-local-loses-alignment.md report already notes that
-O0 gives an over-aligned slot only 8-byte alignment.

## Root cause
Pass: none (front end).
- source/frontend/gen/expr/primary.c:537-545: `if (vtop[1].r & VT_SYM) s = vtop[1].sym; if (s && s->a.aligned) align = ...`
Missing condition: a local (VT_LOCAL lvalue with its `sym`) must give its declared alignment too.

## Regression lock
none

## Likely fix
Take `vtop[1].sym` also for a VT_LOCAL lvalue that names a declared object (not only VT_SYM).

**Fix complexity:** S

## Second way
(of alignof-of-local-ignores-declared-alignment.md: the same `if (vtop[1].r & VT_SYM)`, primary.c:541, reached by a
global.) A `const` scalar global with a known initializer is folded to its value (primary.c:2212-2283): `r` becomes
`VT_CONST` without `VT_SYM`, only `vtop->sym` stays. `__alignof__` then skips the declared alignment, as it does for a
local.

```c
#include <stdio.h>
const int al __attribute__((aligned(16))) = 3;
int al2 __attribute__((aligned(16))) = 3;
int main(void) { printf("%d %d\n", (int)__alignof__(al), (int)__alignof__(al2)); return 0; }
```

| | output |
|---|---|
| gcc, clang | `16 16` |
| tcc -O0, -O1, -O2, -Os | `4 16` |

Programs: `out/f2.c` (judge `o0`, its `align` line), `out/al.c`.
A fix that only adds the `VT_LOCAL` lvalue leaves this one open: take `vtop[1].sym` too when the operand was a plain name
folded to `VT_CONST`.
