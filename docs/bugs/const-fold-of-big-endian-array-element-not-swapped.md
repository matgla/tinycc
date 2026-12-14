# Folded element of a big-endian `scalar_storage_order` const array is not byte-swapped

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `indir`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The speculative inline evaluation reads the raw section bytes of a reversed array element.

## Reproducer
`out/sso.c`:

```c
#include <stdio.h>
struct __attribute__((scalar_storage_order("big-endian"))) S { int a[3]; };
static const struct S s = {{1, 2, 3}};
static inline int get(void) { return s.a[1]; }
__attribute__((noinline)) int dyn(int i) { return s.a[i]; }
int main(void)
{
  printf("%d\n", get() == dyn(1));
  return 0;
}
```

| build | output |
|---|---|
| gcc, clang, tcc -O0 | `1` |
| tcc -O1, -O2, -Os | `0` |

Judge verdict `hit`; -O0 and -O1 rerun on QEMU with `tcc_run`.  At -O1 `main` compares `dyn(1)` with
`#33554432` (0x02000000): `get()` was folded to the raw big-endian bytes of `2` read as a native int.
`out/ssoarg.c` (a scalar big-endian member, not an array element) is right.

## Root cause
Pass: front-end inline constant evaluation. `source/frontend/gen/expr/indir.c:107-151` (`indir`): `vtop->sso_reversed`
is not tested, and the bytes are copied in native order (lines 138-149).  The fold is the only place that reads the
initializer bytes here, and the folded constant in the disassembly is exactly the unswapped word.

Missing condition: the bytes read must be in native order (`!vtop->sso_reversed`), or be swapped.

## Regression lock
none

## Likely fix
Add `!vtop->sso_reversed` to the condition at line 107.

**Fix complexity:** S
