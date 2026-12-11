# ssa:pure_call_cse reuses a pure call's result over a direct write to an address-taken local that is its argument

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (a program from the review of `tcc_ir_opt_yf_promote`; the fault is not in that function) · **Reported by:** claude-sonnet-5-5

## Summary

`sq(x)`, then `x = x + k`, then `sq(x)`, where `x` is a local whose address was passed to some call. The second call is deleted and its result
replaced by the first. Wrong code at -O2 and -Os (-O1 too when the argument is a `double` converted by a library helper). Plain C, no yasc.
`sq` is a static function without side effects (purity PURE).

## Reproducer

```c
#include <stdio.h>

__attribute__((noinline)) static void seti(int *p, int v) { *p = v; }
__attribute__((noinline)) static int sq(int a) { return a * a + 1; }

__attribute__((noinline)) static int t(int k)
{
  int x = k;
  seti(&x, x * 3);
  int r = sq(x);
  x = x + k;
  r += sq(x);
  return r;
}
int main(void)
{
  printf("%d %d\n", t(7), t(-3));
  return 0;
}
```

(the file is `out/pure_call_cse_prog.c` = `out/g4.c` in the review directory)

clang (-O0 with ASan and UBSan, -O2), gcc and tcc -O0, tcc -O1: `1227 227`. tcc -O2, -Os: `884 164`. `TCC_IR_EXEC` names `ssa:pure_call_cse`;
`TCC_DISABLE_PASS=ssa:pure_call_cse` makes it right. Without `seti(&x, ...)` (x not address-taken) it is right.

A second form, `out/g3.c` and `out/g5.c`: `double x`, `(int)x` is a library call (`__aeabi_d2iz`, PURE), `x` rewritten between two conversions:
want `48 -20`, tcc -O1/-O2/-Os `68 -28` (g5).

## Root cause

IR before and after the pass (g4, -O2):

```
0006: PARAM0[call_1] V0             0006: PARAM0[call_1] V0
0007: CALL sq --> T4                0007: CALL sq --> T4
0008: V0 <-- V0 ADD P0              0008: V0 <-- V0 ADD P0          writes the slot of V0
0009: PARAM0[call_2] V0             0009: NOP
0010: CALL sq --> T2                0010: NOP
0011: T5 <-- T4 ADD T2              0011: T5 <-- T4 ADD T4
```

`source/opt/ssa/scalar/gvn.c`, `pcse_same_value` (1406): the argument of an address-taken local is an lvalue operand that is not a VREG (a frame
slot, seen in the disassembly: the `a.is_lval` branch, then `ir_opt_nonvreg_expr_equal`, 1427). For such an operand the function only
asks whether the two operands are the same expression. `pcse_vreg_unchanged`, which looks for a redefinition between the two calls, is called
only for a VREG tag (1421-1426). The scan in `pcse_try` between the two calls uses `pcse_instr_clean` (1331), and that treats `V0 <-- V0 ADD P0` as
clean: a write to a variable's frame slot that is written as the destination of an ordinary instruction has no memory-write hazard. (That the
hazard is not raised is deduced from the result; `ir_q_hazards` was not read.)

Missing condition: **an argument read from a frame slot is not written by any instruction between the two calls, including an ALU
instruction whose destination is that variable**.

## Regression lock

None.

## Likely fix

In `pcse_same_value`, for an lvalue that names a local variable or a stack offset, also require that no instruction between `apos` and `bpos`
has a destination naming the same object (compare with `pcse_vreg_unchanged`, for VAR vregs by vreg and for a STACKOFF by offset range), or refuse
lvalue arguments of local variables whose address was taken.

**Fix complexity:** S

## Second way: address-taken PARAM post-increment then pure reads through its address
Program from the local review pipeline (qwen3.8-flash-next + qwen4-35b-a3b), 2026-12-07. Shortest hit: `r4_3.c`.

```c
#include <stdio.h>
__attribute__((pure,noinline)) int loadp(int *p) { return *p; }
__attribute__((noinline)) int f(int n) {
  int *p = &n;
  int a = loadp(p);
  int b = n++;
  int c = n;
  int d = loadp(p);
  int e = *p;
  return a * 100000 + b * 10000 + c * 1000 + d * 100 + e;
}
int main(void) {
  int i;
  for (i = 0; i < 6; i++)
    printf("%d\n", f(i));
  return 0;
}
```

Correct: gcc, clang with ASan/UBSan, tcc -O0: `1101\n112202\n223303\n334404\n445505\n556606\n`.  
Wrong: tcc -O1, tcc -O2, tcc -Os: `1001\n112102\n223203\n334304\n445405\n556506\n`.  
`TCC_DISABLE_PASS=ssa:pure_call_cse -O1` prints the correct output; disabling `attribute`, `ra:attribute`, `ssa:attribute`, and `flat:attribute` does not.

IR before `ssa:pure_call_cse` contains a direct store to the parameter frame slot followed by a second pure call: `0005: P0 <-- T1 [STORE]`, then `0009: CALL GlobalSym(1594) --> T15`. After the pass, that call is erased (`0008 NOP`, `0009 NOP`) and its use is replaced by the first pure-call result: `0017: T8 <-- T12 MUL #100` instead of using `T15`, so the old incoming value is reused after `n++`.

Missing condition here: a pure call whose argument points to an address-taken PARAM frame slot must not be CSEd across a direct store to that frame slot; this is the same ignored frame-slot write hazard as the report's quoted condition.
