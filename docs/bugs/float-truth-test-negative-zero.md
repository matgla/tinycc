# Floating truth test treats -0.0 as true (`if (x)`, `x ? :`, `x && y`, `while (x)`) on ARM and x86_64, at every -O level

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of vectorize vz_walk; ARM run by the session that merged it) · **Reported by:** claude-sonnet-5-5

## Summary
A double or float used as a condition without a comparison is tested as an integer bit pattern, not as a floating value. -0.0 has a non-zero bit pattern (sign bit) so `if (x)` takes the true branch; C says -0.0 == 0, the test is false. Independent of -O (-O0 .. -Os). `x != 0.0` and `x == 0.0` are right (they use FCMP). NaN is correctly true (bit pattern non-zero).

## Reproducer
Program: /tmp/claude-1000/s/094824459761/scratchpad/c/nz.c (copy below)
```c
#include <stdio.h>
__attribute__((noinline)) int fd(double a){ if (a) return 1; return -1; }
__attribute__((noinline)) int ff(float a){ if (a) return 1; return -1; }
__attribute__((noinline)) int nd(double a){ return !a; }
__attribute__((noinline)) int cd(double a){ return a ? 5 : 6; }
__attribute__((noinline)) int ad(double a, int b){ return a && b; }
__attribute__((noinline)) int wd(double a){ int n=0; while(a){ n++; a=0.0; if(n>3)break;} return n; }
int main(volatile int argc, char**argv){
  volatile double dz=-0.0; volatile float fz=-0.0f; volatile double pz=0.0;
  printf("fd(-0)=%d fd(+0)=%d ff(-0)=%d nd(-0)=%d cd(-0)=%d ad(-0,1)=%d wd(-0)=%d\n", fd(dz), fd(pz), ff(fz), nd(dz), cd(dz), ad(dz,1), wd(dz));
  return 0; }
```
Command: `~/.cache/tinycc-review/hi13/judge86 nz.c`

Output: `o0 nz.c want=[fd(-0)=-1 fd(+0)=-1 ff(-0)=-1 nd(-0)=1 cd(-0)=6 ad(-0,1)=0 wd(-0)=0] O0=[fd(-0)=1 fd(+0)=-1 ff(-0)=1 nd(-0)=1 cd(-0)=5 ad(-0,1)=1 wd(-0)=1]`
(-O1, -O2 identical to -O0; gcc -O2 and clang give the want line). `nd` is right only by accident (`!a` goes through another path); `a != 0.0` (ne.c) is right.

ARM, run on QEMU (mps2-an505) at -O0, -O1 and -O2 (gcc -O2 on the host: `-1 -1`):

```c
#include <stdio.h>
__attribute__((noinline)) int f(double a){ if (a) return 1; return -1; }
__attribute__((noinline)) int g(float a){ return a ? 1 : -1; }
volatile double z = -0.0; volatile float zf = -0.0f;
int main(void){ printf("%d %d\n", f(z), g(zf)); return 0; }
```

tcc prints `1 1` at every level. The assembly shows why: `f` = `orrs.w r2, r0, r1; bne/beq` (the high word of -0.0 is
0x80000000, non-zero), `g` = `cmp r0, #0` (-0.0f = 0x80000000).

## Root cause
source/ir/codegen.c: tcc_ir_codegen_test_gen, lines 1136-1137: for a non-VT_CMP condition it emits `TEST_ZERO vtop` whatever the type, float and double included (the IR is `TEST_ZERO P0; JUMPIF ==`). TEST_ZERO is defined as an integer test of the raw word (see the comment at source/opt/flat/cfg/bool_diamond_branch.c:57: "TEST_ZERO is a 32-bit test; a wider or float operand is a different comparison").
- x86_64: source/backend/arch/x86_64/x86_64-gen.c:2138-2148: loads the xmm into a GPR (`movq r11,xmm0` / `movd r11d,xmm0`, load_value -> emit_xmm_to_gpr, 450-455) and runs `test r,r` (0x85). Bit-wise, so -0.0 != 0.
- ARM: source/backend/arch/arm/thumb/arm-thumb-alu.c:2578-: 64-bit operand `orrs lo,hi` (thumb_try_orrs_zero64) / `cmp lo,#0` for float: same bit-wise test.

Missing condition: the sign bit must be ignored for a float operand (test `bits << 1` / `bits & 0x7fff..`; NaN must stay true), or the frontend must turn a float truth test into `x != 0.0` (FCMP) before emitting TEST_ZERO.

## Regression lock
none

## Likely fix
Cheapest, shared by both targets: in tcc_ir_codegen_test_gen (codegen.c:1136), when vtop is float/double, push 0 of that type and gen_op(TOK_NE) (the compare path that already works) instead of emitting TEST_ZERO. Alternative per backend: x86 `shl r11,1` (or `btr r11,63`) before the test; ARM `lsls`/`bic #0x80000000` on the high word before the `orrs`. Optimizer passes that read TEST_ZERO on a float (opt/ssa/cfg/branch.c, vrp, sccp, known_bits) would then need nothing more only with the frontend fix.

**Fix complexity:** S

## Second way
Belongs to docs/bugs/float-truth-test-negative-zero.md (a floating truth test is done on the raw bits, so -0.0 is
true). That report covers a runtime operand (TEST_ZERO, source/ir/codegen.c:1136); this is a compile-time constant
operand, folded a few lines above in the same function, which its likely fix (push 0, `gen_op(TOK_NE)` before
TEST_ZERO) would not reach.

```c
#include <stdio.h>
__attribute__((noinline)) int g(int x)
{
  int r = 0;
  if (-0.0) r += 1;
  if (-0.0f) r += 2;
  while (-0.0) { r += 4; break; }
  for (; -0.0f; ) { r += 8; break; }
  return r + x;
}
int main(void) { printf("%d\n", g(0)); return 0; }
```

| build | output |
|---|---|
| gcc -O2 (host) | `0` |
| tcc -O0 / -O1 / -O2 / -Os (QEMU) | `15` |

The review's out/b.c (`if (-0.0) r += 1;`: hosts `0`, tcc -O0 `1`) and lines 2-3 of out/a.c (`g`, the `if (-0.0)` term) are this case; judge
verdict `o0`. `-0.0 ? 5 : 6`, `!-0.0` and `-0.0 || x` are right: they go through condition_3way, whose
`gen_cast_s(VT_BOOL)` compares the value. At -O0 `g` is `movs r0,#0; adds r0,#1; bx lr` for `if (-0.0) r+=1`:
the branch is folded away as taken.

Root cause: source/ir/codegen.c, `tcc_ir_codegen_test_gen`, lines 1106-1108: for a VT_CONST operand it tests
`(vtop->c.i != 0) != invert`, the raw 64-bit pattern of the double (or float); -0.0 has the sign bit set. Pass: none
(front end). `if`/`while`/`for` call this function directly (source/frontend/gen/stmt/block.c:813 for `if`), not
condition_3way. The same line misreads a constant `_Complex` (docs/bugs/complex-condition-test-gen-real-part-only.md).

Missing condition: a floating constant must be tested by value (`!= 0.0`), e.g. through `gen_cast_s(VT_BOOL)` as
condition_3way does, before the `c.i != 0` fold.

Likely fix: in the constant branch, for a float/double/long double operand, `vdup(); gen_cast_s(VT_BOOL);` and use
that `c.i` (or fold the whole float case into the fix of float-truth-test-negative-zero.md by turning a floating
operand into `x != 0` before both the constant test and TEST_ZERO).

**Fix complexity:** S
