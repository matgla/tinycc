# `__builtin_abs` / `labs` / `llabs` read a volatile operand twice

**Status:** open · **Severity:** correctness (volatile access duplicated) · **Found:** 2026-12-08 (Sonnet review of `gen_inline_abs_from_vtop`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The inline abs formula `(x ^ (x >> 31)) - (x >> 31)` duplicates the operand with `vdup()` while it is still an lvalue,
so a `volatile` object (a device register) is loaded twice. C requires one access per evaluation, and the two loads
can see different values, giving a result that is the abs of neither.

## Reproducer
`out/vol.c` (the judge rejects it: no `main`; shown by disassembly):

```c
int f(volatile int *p){ return __builtin_labs(*p); }
int g(volatile int *p){ return __builtin_abs(*p); }
int h(volatile int *p){ return __builtin_llabs(*p); }
```

`armv8m-tcc -ccompat -w -O1 -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -fno-pic -mno-sb-relative-got -c`:

```
00000000 <f>:
   0:	6802      	ldr	r2, [r0, #0]
   2:	17d1      	asrs	r1, r2, #31
   4:	6800      	ldr	r0, [r0, #0]
   6:	4048      	eors	r0, r1
   8:	1a40      	subs	r0, r0, r1
```

| | loads of `*p` in f, g, h |
|---|---|
| gcc, clang (any level) | 1 |
| tcc -O0, -O1 | 2 |

`h` takes the 32-bit path as well because of abs-builtin-argument-not-converted.md (an `int` argument to `llabs`).
The run-time value difference cannot be shown on QEMU or the hosts (it needs a register that changes between reads).

## Root cause
Pass: none (front end).
`source/frontend/gen/builtin/string.c:399` (`gen_inline_abs_from_vtop`, `vdup()` of the operand) and the separate copy
for `__builtin_abs` at `source/frontend/gen/expr/primary.c:571`. Neither loads the operand into a register first;
only a VT_CMP operand is materialised (primary.c:568, 595).

Missing condition: the operand is evaluated (loaded) exactly once before it is used twice.

## Regression lock
none

## Likely fix
`gv(RC_INT)` the operand (after converting it to the parameter type) before the first `vdup()`, in both places.

**Fix complexity:** S
