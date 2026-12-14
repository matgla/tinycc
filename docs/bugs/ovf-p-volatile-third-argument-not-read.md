# `__builtin_*_overflow_p` does not read a volatile third argument

**Status:** open · **Severity:** correctness (dropped volatile access, every level) · **Found:** 2026-12-13 (verification of the second review of `unary_builtin_overflow`) · **Reported by:** claude-opus-5-5 (program and verification; condition from the 2026-12-07 Sonnet card)

## Summary
GCC ignores the value of the third argument but evaluates it, side effects included. tcc parses it and pops the unloaded
lvalue, so a volatile object named there is never read. The output-comparing judge cannot see it; the disassembly can.

## Reproducer
`out/vp.c` (compile only):
```c
volatile int v; volatile long long w;
int f(int a,int b){return __builtin_add_overflow_p(a,b,v);}
int g(int a,int b){return __builtin_add_overflow_p(a,b,w);}
int h(int a,int b){return __builtin_add_overflow_p(a,b,*(volatile int *)0x40000000);}
```

| | reads of the third argument |
|---|---|
| arm-none-eabi-gcc -O2 | `f`: `ldr r3, [r3, #0]` of `v`; `g`: `ldrd` of `w`; `h`: `ldr` from 0x40000000 |
| tcc -O0 | `f`, `g`, `h`: none (no access to `v`, `w` or 0x40000000) |

The access is missing from the IR the front end builds, so no level can have it.

## Root cause
Pass: none (front end).
source/frontend/gen/builtin/overflow.c:1031 (`unary_builtin_overflow`): `vpop()` of the dummy operand, without the
volatile read a discarded expression gets (`gv_discarded_volatile`, source/frontend/gen/value/vstack.c:132).
Missing condition: a discarded volatile lvalue is read before it is popped.

## Regression lock
none

## Likely fix
`gv_discarded_volatile();` before the `vpop()` at line 1031 (or `vpop_discarded()`).

**Fix complexity:** S
