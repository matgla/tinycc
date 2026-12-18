# noreturn_call_epilogue_suppress omits the epilogue when a switch table, computed goto, or asm goto exits past the final noreturn call

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `tcc_ir_opt_noreturn_call_epilogue_suppress`) · **Reported by:** Antigravity, 2026-12-16

## Summary

`tcc_ir_opt_noreturn_call_epilogue_suppress` (-O2, -Os) sets `ir->noreturn = 1` when a function has no `RETURNVALUE`/`RETURNVOID`, ends in a noreturn `FUNCCALL*`, and has no `JUMP`/`JUMPIF` targeting past that call. `codegen.c:7867` then skips emitting the function epilogue (`pop {r4, pc}` / `bx lr`). However, a `void` function whose `SWITCH_TABLE`, `IJUMP` (`goto *p`), or `asm goto` branches to the implicit return after the final noreturn call still exits normally and falls off the end of the function without returning.

## Reproducer

Three reproducers (all judged `hit` by `DIR/judge`):

1. `out/p02_noreturn_epilogue_switch.c` (`SWITCH_TABLE` case after `default: abort()`):
```c
#include <stdio.h>
#include <stdlib.h>
int g;
__attribute__((noinline)) void f(int k) {
  switch (k) {
  case 0: g = 1;
  case 1: g += 2;
  case 2: g += 3;
  case 3: g += 4;
  case 4: g += 5;
  default: abort();
  case 5: ;
  }
}
int main(void) {
  f(5);
  printf("g=%d\n", g);
  return 0;
}
```
2. `out/p03_noreturn_epilogue_cgoto.c` (`IJUMP` / `goto *t[...]` to `done:` after `abort()`):
```c
#include <stdio.h>
#include <stdlib.h>
int g;
void f(int c, int x);
int main(void) {
  void (* volatile fp)(int, int) = f;
  printf("before\n");
  fp(1, 42);
  printf("after g=%d\n", g);
  return 0;
}
__attribute__((noinline)) void f(int c, int x) {
  void *t[] = { &&call_abort, &&done };
  goto *t[c & 1];
call_abort:
  g = x;
  abort();
done:
  ;
}
```
3. `out/p05_noreturn_epilogue_asmgoto.c` (`asm goto` to `done:` after `abort()`):
```c
#include <stdio.h>
#include <stdlib.h>
int g;
void f(int c, int x);
int main(void) {
  void (* volatile fp)(int, int) = f;
  printf("before\n");
  fp(1, 42);
  printf("after g=%d\n", g);
  return 0;
}
__attribute__((noinline)) void f(int c, int x) {
  if (c) {
#ifdef __arm__
    asm goto("b %l[done]" :::: done);
#else
    asm goto("jmp %l[done]" :::: done);
#endif
  }
  g = x;
  abort();
done:
  ;
}
```

Output at each level:
- `p02_noreturn_epilogue_switch.c`: clang, gcc, tcc -O0, tcc -O1, tcc -O2 -fno-dce print `g=0`; tcc -O2 and -Os print nothing (crash/hang after `bx ip` jumps past `bl abort` to `.word` literal pool with no `pop {r4, pc}`).
- `p03_noreturn_epilogue_cgoto.c` and `p05_noreturn_epilogue_asmgoto.c`: clang, gcc, tcc -O0, tcc -O1, tcc -O2 -fno-dce print `before\nafter g=0`; tcc -O2 and -Os print nothing (crash/hang after jumping past `bl abort` with no epilogue).

IR of `p02_noreturn_epilogue_switch.c` (`f`) before the pass:
```
0000: CMP P0,#5
0001: JMP to 12  if ">U"
0002: VReg? <-- P0 SWITCH_TABLE #0
...
0012: FUNCPARAMVOID  FUNCPARAMVOID #0
0013: CALL GlobalSym(1719) CALL #0    (abort)
SWTAB 0: min=0 max=5 default=12 targets=[3,4,6,8,10,14]
```

## Root cause

Pass: `opt_dce`-gated `tcc_ir_opt_noreturn_call_epilogue_suppress` (`source/backend/generators/regalloc.c:1245`).
Function: `tcc_ir_opt_noreturn_call_epilogue_suppress` in `source/opt/flat/dce/noreturn_call_epilogue.c:29-103` (lines 79-94).

The pass checks only `TCCIR_OP_JUMP` and `TCCIR_OP_JUMPIF` targets against `last_idx` (`0..last_idx`), ignoring `TCCIR_OP_SWITCH_TABLE` (`targets[]` and `default_target`), `TCCIR_OP_IJUMP` (indirect computed-goto exits), and `asm goto` (`ir->func_has_asm_goto`).

Missing condition: no `SWITCH_TABLE` entry or default target, `IJUMP`, or `asm goto` edge may reach past `last_idx` (the final noreturn call).

## Regression lock

None.

## Likely fix

In `tcc_ir_opt_noreturn_call_epilogue_suppress`: return 0 when `ir->func_has_asm_goto` or any instruction is `TCCIR_OP_IJUMP` (or `TCCIR_OP_SWITCH_LOAD` if unreachable/exit), and for `TCCIR_OP_SWITCH_TABLE` check that `default_target` and every `targets[k]` (after skipping NOPs) are in `[0, last_idx]`.

**Fix complexity:** S
