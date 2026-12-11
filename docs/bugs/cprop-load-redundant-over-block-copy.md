# ssa:cprop (cprop_load_redundant) turns a load after a BLOCK_COPY into a copy of an earlier load of the same address

**Status:** open · **Severity:** correctness (miscompile, plain C) · **Found:** 2026-12-11 (Sonnet review of `tcc_gen_machine_block_copy_mop`; the fault is in another function) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A strcpy of a literal into a local buffer folds to `BLOCK_COPY`. `cprop_load_redundant` scans backwards for an earlier load of the
same deref and stops at stores and call barriers, but not at `BLOCK_COPY`, so a load after the copy becomes `T7 <-- T9 [ASSIGN]`,
the value from before the copy.

## Reproducer
`out/bc_cprop.c`, judged "hit" (hosts and tcc -O0 agree).
```c
__attribute__((noinline)) static unsigned t1(unsigned a, unsigned b){
  char buf[16] __attribute__((aligned(4)));
  unsigned *p=(unsigned*)buf;
  p[0]=a; p[1]=b;
  unsigned r0=p[0];
  strcpy(buf,"abcdefgh");
  return r0 + p[0];}
/* main: printf("%u\n", t1(0x11223344,0x55667788)); */
```
| level | output |
|---|---|
| hosts, tcc -O0 | `1971688869` |
| tcc -O1, -O2, -Os | `574908040` (p[0] read as the old `a`, so the result is `a + a`) |
| tcc -O1 `TCC_DISABLE_PASS=ssa:cprop` | `1971688869` |

`out/h1.c` (function `t1`, a 16-byte buffer and `strcpy` of 14 chars) is the same bug: judged hit, -O1/-O2/-Os first line `199651981`, want `1596432810`.
IR: after `ssa:cmp_loads` the load is `T7 <-- T5***DEREF*** [LOAD]` after the BLOCK_COPY; after `ssa:cprop` it is
`T7 <-- T9 [ASSIGN]`. `TCC_DISABLE_PASS=ssa:cprop` keeps the load.

## Root cause
source/opt/ssa/scalar/cprop.c, `cprop_load_redundant` (the backward scan at lines 258-301; barriers at 264-268): the scan bails on `ssa_op_is_call_barrier` and on
STORE/STORE_INDEXED/STORE_POSTINC when `src.is_lval`. `TCCIR_OP_BLOCK_COPY` writes memory (IR_HZ_MEM_WRITE) and is neither. Its
dest is a STACKOFF with vreg -1, so the dest-vreg check does not catch it. Pass: ssa:cprop. Missing condition: a deref LOAD must not be forwarded over a BLOCK_COPY.

## Regression lock
none.

## Likely fix
Add `TCCIR_OP_BLOCK_COPY` to the ops that stop the scan when `src.is_lval` (or all ops with IR_HZ_MEM_WRITE). Check the other backward scans next to it for the same gap.

**Fix complexity:** S
