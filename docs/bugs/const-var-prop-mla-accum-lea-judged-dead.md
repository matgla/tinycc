# const_var_prop folds a local written through a pointer whose address is an MLA accumulator

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `refresh_stale_var_addrtaken`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`refresh_stale_var_addrtaken` clears `addrtaken` of a VAR whose LEAs all have unread destinations. Its read walk
visits operand slots 0-2 only. When MLA fusion turns `&a + i * j` into `V1 <-- P0 MLA P1 + T0` with `T0 <-- &V0`,
T0 is read only as the accumulator (slot 3), the LEA looks dead, V0 loses `addrtaken`, and `const_var_prop` folds V0
to its only visible definition although `*p = ...` writes it. Wrong code at -O2 and -Os.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) int g(int i, int j, int v)
{
  int arr[4] = {1, 2, 3, 4};
  int a = 1;
  int *p = (int *)((char *)&a + i * j);
  int t = arr[2];
  *p = v + t;
  int u = arr[3];
  return a * 100 + u + arr[0];
}
int main(void){ printf("%d\n", g(0,9,5)); return 0; }
```

| build | output |
|---|---|
| hosts, tcc -O0, -O1 | `805` |
| tcc -O2, -Os | **`105`** |
| tcc -O2 -fno-mla-fusion | `805` |
| tcc -O2, `TCC_DISABLE_PASS=const_var_prop` | `805` |
| tcc -O2, `TCC_DISABLE_PASS=gen:mla_fusion` | `105` (the MLA is not built by that generator) |

`out/h.c` (same `g` plus a struct variant `f`) is judged hit too: `42060 805` wanted, `42060 105` at -O2/-Os.

IR after `esp_cleanup` (-O2; the judge's `irexec` names `esp_cleanup`, the gated pass slot that runs const_var_prop's rounds):
```
0008: V0 <-- #1 [ASSIGN]
0009: T0 <-- &V0
0010: V1 <-- P0 MLA P1 + T0
0011: T2 <-- V1 [ASSIGN]
0012: T3 <-- P2 ADD #3
0013: T2***DEREF*** <-- T3 [STORE]
0014: T4 <-- #1 MUL #100          ; was V0 MUL #100
```

## Root cause
Pass: `const_var_prop` (disabling it fixes the program; -fno-mla-fusion removes the MLA and fixes it too).
`source/opt/flat/scalar/const_var_prop.c`, `refresh_stale_var_addrtaken`: the read walk at line 92
(`for (int slot = 0; slot < 3; slot++)`) never looks at operand 3, so `tmp_read[T0]` stays clear and the LEA at
line 167-189 is judged dead. The stack-address loop at line 155 already handles `IROP_A_SLOT3`. (The max-vreg scan at
38-55 also skips slot 3; a TEMP named only there would get `dest_read = 1` by the `dp > max_tmp` default, so that one is safe.)

Missing condition: every operand that reads the LEA's destination, including the fourth one (IROP_A_SLOT3), makes
the LEA live.

## Regression lock
none

## Likely fix
In the walk at line 92 also record the vreg of `ir->iroperand_pool[q->operand_base + 3]` when
`ir_op_has(q->op, IROP_A_SLOT3)`, as the loop at line 155 does.

**Fix complexity:** S
