# ra:struct_arg_split takes the stores above a label that `goto *p` jumps to for the only writers of a by-value struct argument

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of tcc_ir_opt_struct_arg_split) · **Reported by:** claude-sonnet-5-5

## Summary
`sas_scan` builds its table of entry points (`s->target`) from `is_jump_target` and from the destinations of JUMP, JUMPIF and switch
tables. A label whose address is taken (`&&L`) and that is reached by `goto *p` has none of these: `is_jump_target` means "a
JUMP/JUMPIF targets it" (tccir.h), and the IJMP names no instruction. The pass therefore finds the PARAM that sits at such a label
"in its own basic block", resolves the struct words from the stores above the label, and deletes every store of the slot, so the
trips that come in by `goto *p` pass the words of the first trip. Wrong code at -O1, -O2, -Os under hard float (where SRA leaves the
slot for this pass; the program carries `#pragma comment(option, "-mfloat-abi=hard -mfpu=fpv5-sp-d16")`).

## Reproducer
Program, judged "hit" (clang ASan/UBSan, clang -O2, gcc -O2 and tcc -O0 agree): `out/b1.c`

```c
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "-mfloat-abi=hard -mfpu=fpv5-sp-d16")
#endif
struct sl { const char *p; unsigned n; };
__attribute__((noinline)) unsigned use(struct sl s, unsigned k) { return s.n * 1000u + (unsigned)(unsigned char)s.p[0] + k; }

__attribute__((noinline)) unsigned loop(const char *a, const char *b, unsigned n)
{
  struct sl s;
  unsigned r = 0, i = 0;
  void *t = &&L;
  s = (struct sl){a, n};
L:
  r += use(s, i);
  if (++i < 3) { s = (struct sl){b, n + i}; goto *t; }
  return r;
}
int main(void)
{
  printf("%u\n", loop("A", "B", 4));
  return 0;
}
```

| level | output |
|---|---|
| host (clang ASan/UBSan, clang -O2, gcc -O2), tcc -O0 | `15200` (4065 + 5067 + 6068) |
| tcc -O1, -O2, -Os | `12198` (three times 4065, plus 0+1+2) |

`TCC_DISABLE_PASS=ra:struct_arg_split` gives the right answer (judge: no difference). `TCC_IR_EXEC=200` names no pass for this one
(the IR interpreter has no IJUMP).

IR before / after the pass (-O1; `GlobalSym(1597)` is the label, the IJMP at 0022 jumps to 0008):
```
0005: StackLoc[-12] <-- P0 [STORE]              0005: NOP
0006: T3 <-- P2 [ASSIGN]                        0006: T3 <-- P2 [ASSIGN]
0007: StackLoc[-8] <-- T3 [STORE]               0007: NOP
0008: PARAM0[call_0] StackLoc[-12]    <- L      0008: PARAM0[call_0] P0
0009: PARAM1[call_0] V1                         0009: PARAM1[call_0] T3
                                                0010: PARAM2[call_0] V1
...
0019: StackLoc[-12] <-- P1 [STORE]              0019..0021: NOP   (the stores of the later trips are deleted too)
0021: StackLoc[-8] <-- T7 [STORE]
0022: IJMP GlobalSym(1597)
```

## Root cause
source/opt/flat/memory/struct_arg_split.c: `sas_scan`, lines 368-389 (the `target` table), used at `tcc_ir_opt_struct_arg_split` line 491
(`!s.target[i]`) and `sas_resolve` line 317. Nothing looks at `IR_FN_IJUMP` / `ir->func_has_label_addr`, which `dce`, `dead_vla`,
`global_base_share`, `branch`, `sl_forward`, `byte_store_merge`, `dead_local_slot` and others use to leave such functions alone.

Missing condition: every instruction that control can enter other than by fall-through is in `s->target` (or the function has no IJUMP).

## Regression lock
None.

## Likely fix
In `tcc_ir_opt_struct_arg_split`, next to the static-chain test at line 463: `if (ir_opt_fn_features(ir) & IR_FN_IJUMP) return 0;` (or
`ir->func_has_label_addr`). Or in `sas_scan` return -1 for an IJUMP like for asm (line 356).

**Fix complexity:** S
