# A later argument of a `_chk` call overwrites the temporary slot holding an earlier one

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `chk_call`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`chk_call` parses every argument, copies the SValue into `all_args` and pops it from the vstack. An argument held
in a temporary stack slot (vector element, complex part) is no longer on the vstack, so the next argument's
temporary reuses the same slot and the first value is lost. Hits direct `__builtin___sprintf_chk` and plain
`sprintf` under `-ffortify`.

## Reproducer
```c
#include <stdio.h>
typedef int v4 __attribute__((vector_size(16)));
__attribute__((noinline)) void f(v4 a, v4 c){ char b[64]; __builtin___sprintf_chk(b,0,(__SIZE_TYPE__)-1,"%d %d",(a+a)[0],(c+c)[0]); printf("%s\n",b); }
int main(void){ v4 a={1,2,3,4}, c={10,20,30,40}; f(a,c); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `2 20` |
| tcc -O0, -O1, -O2, -Os | `20 20` |

`out/e_fort.c` (same with plain `sprintf` and `-ffortify`): hosts `2 20`, tcc -O0/-O1 `20 20`.
`out/f_cplx.c` (`__real__(a*a), __real__(c*c)`, a=2, c=3, `_Complex double`): hosts `4.0 9.0`, tcc -O0/-O1 `9.0 9.0`.

## Root cause
Pass: none (front end).
source/frontend/gen/builtin/chk.c:150-155 (prefix) and 203-209 (variadic): `all_args[total_args] = *vtop; vpop();`
with no `pin_call_arg_temp_slot(vtop)`. `unary_funcall` pins such slots (call.c:1743, 1766, 2125, 2220) and
saves/restores `pending_call_temp_slots` (call.c:3517-3553). That the slot is reused is inferred from the outputs
(the first value equals the second); no IR dump was taken.
Missing condition: a saved argument's temporary slot must stay reserved until the call is emitted.

## Regression lock
none

## Likely fix
Call `pin_call_arg_temp_slot(vtop)` before each `vpop()` of a saved argument (chk.c:155, 169, 179, 209), and save /
restore `pending_call_temp_slots` around `chk_call` as `unary_funcall` does.

**Fix complexity:** S
