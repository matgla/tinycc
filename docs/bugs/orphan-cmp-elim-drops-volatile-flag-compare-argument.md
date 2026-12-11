# Removing an unused soft-float compare call drops the volatile read in its argument (-O1 up)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `tcc_ir_opt_orphan_cmp_elim_ex`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification, report)

## Summary
A compare whose result nobody uses (`if (vf < 1.0f) {}`) becomes a flag-compare helper call (`__aeabi_cfcmple`) whose
first argument names the volatile object directly: `PARAM0[call_0] GlobalSym***DEREF***`. `tcc_ir_opt_orphan_cmp_elim_ex`
removes the call as an orphan compare and NOPs its PARAMs, which deletes the volatile read itself. C 5.1.2.3p6: the
access is observable behaviour. The output-comparing judge cannot see it; the disassembly can.

## Reproducer
`out/vol_flagcmp.c` (no `main`: judged `rejected`, link only; the defect is shown by disassembly):

```c
volatile float vf; int g;
void e(int a){ g = a; if(vf<1.0f){} g = a+1; }
```

`armv8m-tcc -ccompat -w -O<n> -fno-pic -mno-sb-relative-got -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -c`:

| level | `e` |
|---|---|
| tcc -O0 | `ldr r0, [r0]` of `vf`, `bl __aeabi_cfcmple`, both stores of `g` |
| tcc -O1, -O2, -Os | `adds r1, r0, #1; str r1, [g]; bx lr`: **no read of `vf`** |
| -O1 with `-fno-dce` and `TCC_DISABLE_PASS=jt:orphan` | the `ldr` of `vf` and the call stay |

Either switch alone does not help: both call sites below remove it. IR before optimizations:

```
0002: PARAM0[call_0] GlobalSym(1235)***DEREF***     the volatile read of vf
0003: PARAM1[call_0] #1065353216
0004: CALL GlobalSym(1239) CALL #2                  __aeabi_cfcmple
0005: JMP to 6  if ">=S"
```

## Root cause
Pass: `jt:orphan` (`source/backend/generators/regalloc.c:634`, `run_jump_threading_loop`) and the unnamed call in the
late cleanup cascade gated by `opt_dce` (`source/ir/regalloc_entry.c:740`); both call `tcc_ir_opt_orphan_cmp_elim`.
`source/opt/flat/dce/orphan_cmp_elim.c:tcc_ir_opt_orphan_cmp_elim_ex`: line 109 asks
`tcc_ir_instr_access_is_volatile` of the CALL quad only; line 122 (`ir_opt_nop_call_params`) then NOPs every PARAM of
the call id, including one whose operand is volatile memory.

Missing condition: no PARAM of a removed flag-compare call is a volatile access.

Same kind of fault as const-call-replace-drops-volatile-argument-read.md, in another function.

## Regression lock
None.

## Likely fix
For a flag-compare call, before line 112 skip the candidate if `tcc_ir_instr_access_is_volatile` holds for any PARAM
with its call id (or turn such a PARAM into a volatile load into a fresh temp instead of a NOP).

**Fix complexity:** S
