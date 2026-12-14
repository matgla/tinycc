# A GNU union cast hands back an lvalue into a stack temp slot that the next union cast in the same expression reuses, so the first cast result is overwritten before it is read

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-09 (local review pipeline) · **Reported by:** qwen4-35b-a3b (report, reproducer) + qwen3.8-flash-next (analysis)

## Summary

`tcc -O0` (and therefore every `-O` level, since the frontend produces the wrong IR) miscompiles two GNU union casts whose results are live at the same time: the runtime path of `unary_union_cast` stores each cast result into a temp local obtained from `get_temp_local_var()` and pushes an `VT_LOCAL | VT_LVAL` pointing at it, without reserving that slot until the value is read. The frontend IR shows both casts using the *same* temp slot (`?131070`): the first cast stores its operand, its address is taken, then the second cast stores over the same slot, and only afterwards are both dereferenced — so the first operand's value is lost.

`two_live(3, 4)` therefore computes `4 + 4 = 8` instead of `3 + 4 = 7`; `nested(5)` computes `6 + 6*2 = 18` instead of `5 + 6*2 = 17`. `mixed(6)`, where the first cast result goes into a real named local (`StackLoc[-4]`) and is stored, is correct (`18`).

The wrongness is in the IR the frontend wrote, not in a pass: `irexec` names no pass (its reference *is* the frontend IR), and every `TCC_DISABLE_PASS` run still prints the wrong answer. Judge verdict for this shape is **o0**: `tcc -O0` already differs from the agreeing hosts, so the `-O` passes are not the cause; `-O1/-O2/-Os` were not compared because the judge stops at `-O0`.

The reviewer's analysis demoted this shape ("Path 4 … speculative because `r2_4.c` did not break it") and elsewhere says `r1_7.c` "targeted `packed_member_is_vtop`, but the predicate did not run in a way that affected program values". Both statements are contradicted by the material: the program's own target line is `unary_union_cast - condition 1 - two union-cast results live at once must not share one temp slot`, and it does miscompile at `-O0` in exactly the way Path 4 predicts (`a + b` becoming `b + b`-shaped, i.e. `4+4` and `6+6*2`).

## Reproducer

```c
// target: unary_union_cast - condition 1 - two union-cast results live at once must not share one temp slot
#include <stdio.h>

union B { int i; unsigned char c[4]; };

__attribute__((noinline))
int two_live(int a, int b)
{
    return ((union B)a).i + ((union B)b).i;
}

__attribute__((noinline))
int nested(int a)
{
    return ((union B)((union B)a)).i + ((union B)(a + 1)).i * 2;
}

__attribute__((noinline))
int mixed(int a)
{
    union B x;
    x = (union B)a;             /* runtime temp path, then a real store */
    return x.i + ((union B)(a * 2)).c[0];
}

int main(void)
{
    printf("%d %d %d\n", two_live(3, 4), nested(5), mixed(6));
    return 0;
}
```

- correct (gcc, clang with ASan/UBSan): `7 17 18` (exit 0)
- wrong (`tcc -O0`): `8 18 18` (exit 0) — verdict **o0**, so `-O0` is the wrong one; `-O1/-O2/-Os` not compared.

IR the passes start from (`TCC_IR_EXEC_DUMP=1`, "as the frontend wrote it") — note the repeated `?131070`:

```
=== two_live ===
0000: ?131070 <-- P0 [LOAD]        # ((union B)a).i  -> temp slot
0001: T1 <-- &?131070              # its address taken
0002: ?131070 <-- P1 [LOAD]        # ((union B)b).i  -> SAME slot, overwrites P0
0003: T3 <-- &?131070
0004: T4 <-- T1***DEREF*** ADD T3***DEREF***   # both loads now read P1 -> 4+4 = 8
0005: RETURNVALUE T4

=== nested ===
0000: ?131070 <-- P0 [LOAD]        # inner cast of a
0001: T1 <-- &?131070
0002: ?131070 <-- P0 ADD #1        # (union B)(a+1) -> SAME slot, overwrites a
0003: T3 <-- &?131070
0004: T4 <-- T3***DEREF*** SHL #1
0005: T5 <-- T1***DEREF*** ADD T4 # 6 + 12 = 18 instead of 5 + 12 = 17
0006: RETURNVALUE T5

=== mixed ===   (correct: the first result goes to a real local)
0002: StackLoc[-4] <-- T1 [STORE]
```

What the passes leave: **nothing** — "IR after the pass irexec blames" is `(none)` (irexec blames no pass), and the `-dump-ir-passes=all` run reports "the suspect pass changed nothing visible, or it has no dump". The wrongness is already present in the frontend IR.

`TCC_DISABLE_PASS` runs (all at `-O0`, all still `8 18 18`): `unary`; `ra,unary`; `ssa,unary`; `flat,unary`; and `<every gated pass>`. No gated pass name makes `-O1` correct, because the frontend IR is already wrong — consistent with the o0 verdict.

## Root cause

`source/frontend/gen/expr/unary.c:function unary_union_cast`, runtime path at lines 230-253:

```c
int tmp_loc = get_temp_local_var(u_size, u_align, &vr_tmp);
gen_cast(&mtype);
...
dst_sv.r = VT_LOCAL | VT_LVAL;  dst_sv.vr = vr_tmp;  dst_sv.c.i = tmp_loc;
vpushv(&dst_sv); vswap(); vstore(); vtop--;
dst_sv.type = *type; vpushv(&dst_sv);
```

Each union cast takes a temp slot, stores the converted operand there, drops the lvalue and pushes a fresh `VT_LOCAL | VT_LVAL` for the union type. Nothing marks the slot as reserved for as long as that lvalue can still be read, so a second union cast in the same expression is free to be given the same slot — which the IR shows (`?131070` twice), with the second store landing between the first address computation and the first load.

Missing condition: the temp slot behind a union-cast lvalue must stay reserved (or the result must be materialised into a value) until that lvalue is loaded, so two live union-cast results in one expression cannot share one slot.

The deciding fact for *which* side must change lies in code not in the pack: `get_temp_local_var()` (`source/frontend/gen/value/load.c:57`, only its signature is shown) is not visible, so it is not shown whether it returns the same slot for repeated equal-size/alignment requests inside one function or whether some caller relies on that reuse. That function's body must be checked before choosing between the fixes below. Note also that this is a frontend miscompile: no listed tool compares against anything other than the frontend IR, so `irexec` cannot blame a pass here.

## Regression lock

None.

## Likely fix

1. Reserve the temp: in `unary_union_cast` (unary.c:230-253), keep the cast's temp slot occupied (a reservation/liveness mark released when the union-typed lvalue is loaded or when the enclosing expression's value stack no longer holds it) so a later `get_temp_local_var()` cannot hand out the same slot. Cost: extra frame space for nested/live union casts, and a release point that must be found on every path that consumes the lvalue — the risky part is knowing that point, since the lvalue can be addressed (`((union B)x).c[0]`, `&((union B)x).i`).
2. Do not use a stack temp for the small case: materialise the converted operand into a value register and hand back the union-typed value where an lvalue is not required (falling back to the current temp path only when the address of the member can be taken). Cost: needs a reliable "address can still be taken" test at that point; otherwise it changes codegen for every union cast.

Both need the body of `get_temp_local_var()` read first. Not verified (no compiler change made).

**Fix complexity:** M

## Missing evidence

- The body of `get_temp_local_var()` (`source/frontend/gen/value/load.c:57`, 43 lines) — it decides whether the shared slot comes from slot reuse inside that helper or from `unary_union_cast` failing to reserve it. No tool in the list gives it; it must be read from the source.
- The value stack at the point of the second cast (whether `dst_sv.c.i`/`vr` differ between the two casts) — `print_vstack` output is not exposed by `--ir-dump`, `-dump-ir`, `-dump-ir-passes`, `TCC_IR_EXEC` or `TCC_DISABLE_PASS`; only a source-level trace would give it.
- `-O1/-O2/-Os` outputs: the judge stops at `-O0` (o0 verdict), so nothing shows whether any pass would additionally change the result. No tool listed produces those comparisons for this program.
- The `-dump-ir-passes=all` and "IR after the pass irexec blames" dumps are empty for this bug (no pass is blamed, no visible change), so they add nothing; `TCC_IR_VERIFY` was not run and would only confirm well-formedness, not the missing reservation.

## Full program

```c
// target: unary_union_cast - condition 1 - two union-cast results live at once must not share one temp slot
#include <stdio.h>

union B { int i; unsigned char c[4]; };

__attribute__((noinline))
int two_live(int a, int b)
{
    return ((union B)a).i + ((union B)b).i;
}

__attribute__((noinline))
int nested(int a)
{
    return ((union B)((union B)a)).i + ((union B)(a + 1)).i * 2;
}

__attribute__((noinline))
int mixed(int a)
{
    union B x;
    x = (union B)a;             /* runtime temp path, then a real store */
    return x.i + ((union B)(a * 2)).c[0];
}

int main(void)
{
    printf("%d %d %d\n", two_live(3, 4), nested(5), mixed(6));
    return 0;
}
```
