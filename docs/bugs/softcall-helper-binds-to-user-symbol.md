# A soft-float helper call binds to whatever the user's scope has under the helper's name

**Status:** open · **Severity:** correctness (miscompile, crash) · **Found:** 2026-12-08 (Sonnet review of `tcc_ir_put_soft_call`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`__builtin_fmin` / `__builtin_fmax` on `double` become calls to `fmin` / `fmax`.
`tcc_ir_put_soft_call()` gets the symbol with `external_global_sym()`, which does
`sym_find(name)` and returns any visible identifier of that name: a file-scope `static`
object, a block-scope `static`, or a `static` function. The call then goes to it.

## Reproducer

`out/e.c` (jumps into an `int` object):

```c
#include <stdio.h>
static int fmin = 7;
__attribute__((noinline)) double lo(double a, double b) { return __builtin_fmin(a, b); }
int main(void) { printf("%g\n", lo(1.0, 2.0)); printf("%d\n", fmin); return 0; }
```

Hosts: `1`, `7`. tcc -O0: exit 1, no output.

`out/f.c` (block scope): `static double fmin; fmin = __builtin_fmin(a, b); return fmin;`
Hosts: `1`. tcc -O0: exit 1, no output.

`out/g.c` (silent wrong value): a `static double fmax(double, double)` that prints "mine" and
adds, with `<math.h>` not included. `__builtin_fmax(1.0, 2.0)` is then printed, followed by a
direct call of the static function.
Hosts: `2`, `mine`, `2`. tcc -O0: `mine`, `3`, `mine`, `2`.

| program | hosts | tcc -O0 | tcc -O1 | tcc -O2 |
|---|---|---|---|---|
| e.c | `1` `7` | exit 1, no output | HardFault, exit 1 | HardFault, exit 1 |
| f.c | `1` | exit 1, no output | | |
| g.c | `2` `mine` `2` | `mine` `3` `mine` `2` | same as -O0 | same as -O0 |

Every level is wrong (the judge's `o0` verdict; -O1/-O2 runs by verification). For `e.c`, the
objects at -O0, -O1, -O2 and -Os all carry `R_ARM_THM_JUMP24 fmin` against the LOCAL OBJECT
symbol `fmin`.

An automatic local named `fmin` (`out/c.c`) did not fail.

## Root cause

Pass: none (IR generation). `source/ir/gen/softfloat.c:46` (`tcc_ir_put_soft_call`), through
`source/frontend/gen/value/strlit_pool.c:141` (`external_global_sym`). The names come from
`tcc_get_abi_softcall_name()`; `fmin`, `fmax`, `fminf`, `fmaxf` are not in the reserved `__`
namespace.

**Missing condition:** the symbol of a compiler-generated helper call must be the external
library function, not whatever identifier of that name is visible at the point of the call.

## Regression lock

none.

## Likely fix

Resolve helper symbols without the user's scope: either call runtime entry points with reserved
names (e.g. `__tcc_fmin`, aliases in the runtime) for the four `fmin`/`fmax` names, or add a
helper-symbol lookup that always yields an external ELF symbol and never a user's `static`.
A user's `static` and the library's global can share a name in one object, so the second way
needs a separate Sym and ELF entry.

**Fix complexity:** M
