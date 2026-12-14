# struct_copy_roundtrip_elim removes `B = A; ...; A = B` over an inline asm that writes A

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `tcc_ir_opt_struct_copy_roundtrip_elim`) · **Reported by:** claude-sonnet-5-5

## Summary
The pass drops the pair `memcpy(B, A, n); memcpy(A, B, n)` and says it may do so only when "A is provably unmodified across the
pair".  The scan between the two calls (lines 312-338) breaks on a call, a STORE / STORE_INDEXED / STORE_POSTINC, a jump or a jump
target.  Every other op is benign to it.  `INLINE_ASM` (with its `ASM_INPUT` / `ASM_OUTPUT` markers) is not on the list, so an asm
statement with an `"=m"` output that writes into A sits between the copies and the pair is removed.  The asm's write to A should
have been undone by the second copy; it survives.  Wrong code at -O1, -O2 and -Os.  Not in README.md: the asm reports there name
other passes (`entry_store`, `csfwd`, `call_chain_rename`, ...).

## Reproducer
Program: `~/.cache/tinycc-review/son55/struct_copy_roundtrip_elim__tcc_ir_opt_struct_copy_roundtrip_elim/out/p3.c`
```c
#include <stdio.h>
#include <string.h>
struct S { int x[24]; };
__attribute__((noinline)) int f(int v)
{
  struct S b, a;
  for (int i = 0; i < 24; i++) a.x[i] = v + i;
  memcpy(&b, &a, sizeof a);
#if defined(__TINYC__) || defined(__arm__)
  __asm__ volatile("str %1, %0" : "=m"(a.x[2]) : "r"(v * 100));
#else
  __asm__ volatile("movl %1, %0" : "=m"(a.x[2]) : "r"(v * 100));
#endif
  memcpy(&a, &b, sizeof a);
  return a.x[2] + a.x[3];
}
int main(void)
{
  printf("%d\n", f(5));
  return 0;
}
```
`b` is only a round-trip buffer, so after the second copy `a.x[2]` is 7 again and `a.x[3]` is 8.

| level | output |
|---|---|
| clang (ASan, UBSan), clang -O2, gcc -O2, tcc -O0 | `15` |
| tcc -O1, -O2, -Os | `508` |

`./judge out/p3.c` says `hit`.  With `-fno-redundant-store-elim` (the gate of both calls of the pass) the two `memcpy` calls stay.
`TCC_DISABLE_PASS=ssa:struct_copy_roundtrip` is not enough: the pass also runs once in `run_store_load_fwd_passes`
(`source/opt/function_pipeline.c:148`), and that call removes the pair here.

## Root cause
`source/opt/flat/memory/struct_copy_roundtrip_elim.c`, `tcc_ir_opt_struct_copy_roundtrip_elim`, scan loop 312-338.  IR given to
the pass:
```
0018: CALL GlobalSym(1590) --> VReg?          C1: memcpy(&b, &a, 96)
0019: T7 <-- Addr[StackLoc[-200]]
0020: T8 <-- T7 ADD #8
0021: T9 <-- P0 MUL #100
0022: VReg? <-- T8***DEREF***                 ASM_INPUT / ASM_OUTPUT / INLINE_ASM: writes a.x[2]
0023: VReg? <-- T9
0024: VReg? <-- #0
0025: T8***DEREF*** <--
...
0031: CALL GlobalSym(1590) --> VReg?          C2: memcpy(&a, &b, 96)
```
None of those ops is a STORE, so `ok` stays 1.  The `b_ok` scan (391-412) looks at B only, and the asm names A.
Missing condition: no `TCCIR_OP_INLINE_ASM` (and no other op that writes memory without being a call or a STORE: `SETJMP` buffer,
`BLOCK_COPY`) between C1 and C2.

## Likely fix
In the loop at 312-338 set `ok = 0` for `TCCIR_OP_INLINE_ASM`, `TCCIR_OP_ASM_OUTPUT`, `TCCIR_OP_SETJMP`, `TCCIR_OP_NL_SETJMP`,
`TCCIR_OP_BLOCK_COPY`, `TCCIR_OP_BUILTIN_APPLY` and `TCCIR_OP_VLA_ALLOC`; or use the op-property table (`IR_HZ_MEM_WRITE` in
`source/ir/op_props.c`) instead of a list of three store ops.

**Fix complexity:** S
