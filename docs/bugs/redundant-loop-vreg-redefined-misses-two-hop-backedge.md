# `redundant_loop_vreg_redefined` misses a two-hop backward edge carrying a post-compare def back to the compare

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (function review) · **Reported by:** Antigravity, 2026-12-16
**Fix complexity:** M

## Summary
`redundant_loop_vreg_redefined` checks whether a definition `d > cmp_idx` can reach `cmp_idx` by scanning backward branches only at indices `b >= d`. When `d` branches backward to an unconditional jump at `u` in `(cmp_idx, d)` which in turn branches backward to `t` in `(guard_idx, cmp_idx]`, the single-hop scan from `d` misses `u`, returns `0`, and `tcc_ir_opt_redundant_loop_check` deletes the inner compare and branch even though `vr` changed.

## Reproducer
Program: `out/t14_reassoc_loop.c` (`test_redundant_loop_two_hop`).

```c
#include <stdio.h>

__attribute__((noinline)) void clobber_mem(int *p) { *p = 100; }

__attribute__((noinline)) int test_reassoc_addrtaken(int a)
{
  int b[4];
  b[0] = 1; b[1] = 2; b[2] = 3; b[3] = 4;
  int x = a + 1;
  clobber_mem(&a);
  int y = x + 2;
  return y + b[0];
}

__attribute__((noinline)) int test_reassoc_local(int k)
{
  int v = k;
  int *p = &v;
  int x = v + 10;
  clobber_mem(p);
  int y = x + 20;
  return y + v;
}

__attribute__((noinline)) int test_redundant_loop_two_hop(int i, int n)
{
  int b[4];
  b[0] = 1; b[1] = 3; b[2] = 4; b[3] = 5;
  int s = 0;
  int iter = 0;
  while (i < 10)
  {
    s += b[0];
    iter = 0;
  check:
    if (i < 10)
      s += 1;
    else
      s += 100;
    if (iter > 0)
      goto out_inner;
    iter++;
    goto do_inc;
  back:
    goto check;
  do_inc:
    i += 20;
    goto back;
  out_inner:
    if (n > 100)
      break;
  }
  return s + b[n & 3];
}

int main(void)
{
  printf("%d %d %d\n",
         test_reassoc_addrtaken(5),
         test_reassoc_local(5),
         test_redundant_loop_two_hop(5, 1));
  return 0;
}
```

- Hosts (`clang` ASan/UBSan, `clang -O2`, `gcc -O2`) and `tcc -O0`: `9 135 105`
- `tcc -O1`, `-O2`, `-Os`: `9 135 6` (`irexec` blames `esp_cleanup`)

IR of `test_redundant_loop_two_hop` before and after `esp_cleanup` (`tcc_ir_opt_redundant_loop_check`):
```
0006: CMP P0,#10            (guard_cmp_idx = 6, exit_target = 29)
0007: JMP to 29  if ">=S"
0008: V0 <-- V0 ADD #1
0009: V1 <-- #0 [ASSIGN]
0010: CMP P0,#10            (cmp_idx = 10 -> NOPed by esp_cleanup)
0011: JMP to 14  if ">=S"   (-> NOPed by esp_cleanup)
...
0021: JMP to 10             (backward branch at 21 < d = 23, target 10 <= cmp_idx)
0022: T1 <-- P0 ADD #20
0023: P0 <-- T1 [STORE]     (d = 23, redefines P0)
0024: JMP to 21             (backward branch at 24 >= d, target 21 > cmp_idx)
```

## Root cause
Pass: `esp_cleanup` (`tcc_ir_opt_redundant_loop_check`).
In `source/opt/flat/scalar/redundant_loop_check.c`, `redundant_loop_vreg_redefined` (lines 38–46) checks whether a definition `d >= cmp_idx` can reach `cmp_idx` via:
```c
for (int b = d; b <= scan_end && b < n; b++) {
  ...
  if (t > guard_idx && t <= cmp_idx && t <= b)
    return 1;
}
```
Here `d = 23` jumps backward at `24` to `21` (`21 > cmp_idx = 10`), and `21` (`< d`) jumps backward to `10` (`<= cmp_idx`). Because the scan only inspects branches `b >= d`, it never sees `0021: JMP to 10`. Unlike `redundant-loop-check-guard-does-not-dominate.md`, here the guard dominates `cmp_idx`, `P0` is not address-taken, and there is no `IJUMP`, `SWITCH_TABLE`, or `asm goto`.

Missing condition: a definition `d` in `[cmp_idx, scan_end]` must be treated as redefining `vr` at `cmp_idx` whenever any path from `d` (including multi-hop backward branches through `(cmp_idx, d)` or past `scan_end`) reaches `(guard_idx, cmp_idx]` without passing through `guard_idx`.

## Regression lock
None.

## Likely fix
Compute reachability on the CFG from `d` to `cmp_idx` without passing through `guard_idx` (or check if any backward branch in `(cmp_idx, scan_end]` targets `(guard_idx, cmp_idx]` when a def exists in `[cmp_idx, scan_end]`, or retire `tcc_ir_opt_redundant_loop_check` in favour of SSA VRP/branch).
