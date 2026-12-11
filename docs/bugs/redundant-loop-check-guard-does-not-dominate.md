# redundant_loop_check: the loop's guard decides a compare it does not dominate, or whose counter has changed

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (verification of the card of `tcc_ir_detect_loops`) · **Reported by:** claude-opus-5-5

## Summary

`while (c < n || i < 10) if (i < 10) ...`: the second `i < 10` is taken for true. The pass assumes that the exit test near the
loop's first instruction holds everywhere in the loop. Eight programs, four missing conditions. Wrong code at -O1, -O2 and -Os. No asm and no
extension is needed (A, B, D).

## Reproducer

The pass (`esp_cleanup`, after `entry_store`) only runs when `entry_store` changed something; the array `b` is there for that.

```c
#include <stdio.h>
#define B int b[4]; b[0] = 1; b[1] = 3; b[2] = 4; b[3] = 5;

/* A: the guard is behind another test */
__attribute__((noinline)) int fa(int i, int n, int k, int c)
{
  int s = 0; B
  while (c < n || i < 10) { if (i < 10) s += 1; else s += 100; i++; c++; s += b[0]; }
  return s + b[k & 3];
}
/* B: a jump into the body, past the guard */
__attribute__((noinline)) int fb(int i, int n, int k)
{
  int s = 0; B
  if (n) goto mid;
  while (i < 10) { s += b[0]; mid: if (i < 10) s += 1; else s += 100; i++; }
  return s + b[k & 3];
}
/* C: the compare stands before the guard */
__attribute__((noinline)) int fc(int i, int n, int k)
{
  int s = 0; B
  while (({ if (i >= 10) s += 100; i < 10; })) { i++; s += b[0]; }
  return s + b[k & 3];
}
/* D: the counter is written through its address */
__attribute__((noinline)) void w(int *p) { *p += 4; }
__attribute__((noinline)) int fd(int n, int k)
{
  int s = 0, i = k, *p = &i; B
  while (i < 10) { s += b[0]; w(p); if (i < 10) s += 1; else s += 100; i++; }
  return s + b[k & 3];
}
/* E: a computed goto takes the new counter back to the compare */
__attribute__((noinline)) int fe(int i, int n, int k)
{
  static void *t[] = {&&top, &&out};
  int s = 0; B
  while (i < 10) { s += b[0]; top: if (i < 10) s += 1; else s += 100; i += 4; goto *t[i > n]; out:; }
  return s + b[k & 3];
}
int main(void)
{
  printf("%d %d %d %d %d\n", fa(7, 6, 1, 0), fb(12, 1, 1), fc(7, 1, 1), fd(1, 7), fe(7, 12, 1));
  return 0;
}
```

| | -O0, clang | -O1, -O2, -Os |
|---|---|---|
| A | 312 | **15** |
| B | 103 | **4** |
| C | 106 | **6** |
| D | 106 | **7** |
| E | 105 | **6** |

Each was run as a program of its own: `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O1"`. Right with
`TCC_DISABLE_PASS=esp_cleanup`. clang with `-fsanitize=undefined,address` is silent. `TCC_IR_EXEC=200` names the pass for A to D:
`after esp_cleanup: input 21: returns 0x1b, was 0x522`; it does not support IJUMP (E).

More ways past the guard, each a program of its own with the array `b` as above:

```c
/* F: a switch enters the body (SWITCH_TABLE) */
  switch (x) { default: return -1;
  case 0: while (i < 10) { s += b[0];
  case 1: if (i < 10) s += 1; else s += 100;
  case 2: s += 3;
  case 3: s += 4;
  case 4: s += 5;
  case 5: i++; } }
/* G: the body lies behind the back edge, in (end, exit target) */
  if (k) goto mid;
  for (; i < 10; c++) { s += b[0]; mid: if (i < 10) s += 1; else s += 100; if (c > n) break; }
/* H: the same, and the code belongs to no loop */
  if (k) goto tail;
  for (; i < 10; c++) { s += b[0]; if (c > n) { s += 7; tail: if (i < 10) s += 1; else s += 100; s += n; goto out; } }
  s += 50;
out:
```

With i = 12 and the entry from outside: F (x = 1) 115, **16** at -O1, -O2, -Os; G (k = 1) 103, **4**; H (k = 1) 105, **6**. `TCC_IR_EXEC=200` names `esp_cleanup` for each, clang is silent.

## Root cause

`source/opt/flat/scalar/redundant_loop_check.c`, `tcc_ir_opt_redundant_loop_check`. A, before and after:

```
0005: CMP P3,P1                     0005: CMP P3,P1
0006: JMP to 9  if "<S"             0006: JMP to 9  if "<S"
0007: CMP P0,#10                    0007: CMP P0,#10
0008: JMP to 22  if ">=S"           0008: JMP to 19  if ">=S"
0009: CMP P0,#10                    0009: V0 <-- V0 ADD #1
0010: JMP to 13  if ">=S"
```

- A: the guard search (75-112) takes the first suitable CMP in `[header, header + 4]` and steps over other instructions, jumps included.
  Missing condition: **the guard dominates the compare**.
- B: nothing asks whether a jump enters `(guard, scan_end]` from elsewhere. `scan_end` (131) can also lie past the loop. The same missing
  condition. `tcc_ir_detect_loops` gives a range of instructions, not a loop with one entry.
- C: the scan (133) begins at `start_idx`, before the guard. `redundant_loop_vreg_redefined` only looks behind the guard and finds nothing.
- D: `redundant_loop_vreg_redefined` (25-49) looks at `dest` vregs only. Missing condition: **the counter's address is not taken** (or no call, store
  or asm between the two compares can write it).
- E: the same function follows JUMP and JUMPIF back edges only (42), not IJUMP. A SWITCH_TABLE back edge exists (the dispatch can lie
  behind the case bodies), but the code gets to the dispatch by a JUMP back to the head of the switch, which the scan sees: tried, right.
  `asm goto`: not run.
- F, G, H: the missing condition of B. G and H lie in `(end, scan_end]`, which is scanned although the range of the loop ends before.

Looked at and not broken: `*p` compared twice with a store through `q` between (each read has an address temp of its own,
`T0 <- P0` and `T3 <- P0`, and neither is a copy of the other); a narrowing copy (`signed char c = i`) is a SHL/SAR pair and not a plain copy; `int j = (long long)i` goes
through a chain of three copies and only one is followed. The last one is luck: the pass does not compare the widths of the copy.

## Regression lock

None.

## Likely fix

Use the CFG: the guard's block, entered by its fall-through edge, must dominate the compare's block, and no path from the guard to the
compare may redefine the counter; refuse an address-taken counter. `ssa:vrp` and `ssa:branch` do the same job on SSA with
dominators. Measure first whether this pass still earns anything; removing it would close all five.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: tcc_ir_opt_redundant_loop_check in redundant_loop_check.c works on a linear instruction range; the fix needs dominator and entry-path questions from the CFG (or dropping the pass in favour of ssa:vrp and ssa:branch), plus an address-taken refusal.)
