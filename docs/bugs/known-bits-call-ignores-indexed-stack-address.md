# known_bits: a call that gets `&local + variable index` does not invalidate the slots' known values

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (reviewing `tcc_ir_opt_const_local_table`; the function itself is not at fault) · **Reported by:** claude-sonnet-5-5

## Summary

`known_bits` keeps a per-slot constant for every frame slot written by a constant STORE. A call invalidates them only if one of
its arguments is a tracked stack address (`kb_call_exposes_stack_addr`). The address of an element with a variable index,
`T2 <-- Addr[StackLoc[-20]] ADD T1` (T1 not constant), is not tracked, so the call is taken for harmless and the later loads of the
array fold to the old constants. Wrong code at -O1, -O2, -Os; -O0 correct.

## Reproducer

Program: `~/.cache/tinycc-review/batch3/tcc_ir_opt_const_local_table/out/d2.c`

```c
#include <stdio.h>
__attribute__((noinline)) void bump(int *p, int x) { *p += x; }
__attribute__((noinline)) int f(int i, int x) {
  int t[4] = {10, 20, 30, 40};
  bump(&t[i & 3], x);
  return t[0] + t[1] * 2 + t[2] * 3 + t[3] * 4;
}
int main(void){
  for (int i=0;i<4;i++) printf("%d\n", f(i, 100+i));
  return 0;
}
```

want (clang -O2, gcc -O2, tcc -O0): 400 502 606 712. tcc -O1, -O2, -Os: 300 300 300 300 (the return is folded to `#300`).
Same with `__atomic_fetch_add(&t[i & 3], x, __ATOMIC_SEQ_CST)` (libcall). The judge's IR interpreter names `known_bits`.

## Root cause

source/opt/flat/scalar/known_bits.c: `kb_dest_track_tmp_addr` (about lines 927-985) records a stack offset for `T <- &slot`,
`T <- T' (+/-) imm`, but not for `T <- &slot ADD T1` with a non-constant T1 (nor for an ADD whose src1 is a direct frame address
at all). `kb_value_is_stack_addr` (line 223) therefore answers 0 for the call's PARAM, `kb_call_exposes_stack_addr` returns 0,
`stack_addr_escaped` stays 0 and `kb_call` (line 1612) keeps the slot table. Missing condition: any TEMP derived from a frame
address by an arithmetic op with an unknown operand must count as a stack address when it reaches a call, a store, or a return.

## Regression lock

none

## Likely fix

In `kb_dest_track_tmp_addr`, for ADD/SUB where either source is a direct frame address or a tracked address TEMP and the other
is not a constant, set a "points into the frame, offset unknown" flag on the dest TEMP and let `kb_value_is_stack_addr` return 1
for it (then `stack_addr_escaped` is set at the call or at a store of the value).

**Fix complexity:** S
