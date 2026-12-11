# `int (*q)[m]`: the row-size slot is read but never written, so indexing a pointer-to-VLA parameter miscompiles at -O0

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-10 (local review pipeline) · **Reported by:** qwen4-35b-a3b (report, reproducer) + qwen3.8-flash-next (analysis)

## Summary

`sum_pvla` and `box_pvla` in r2_4.c take a pointer to a VLA row, `int (*q)[m]`, and index through it. The frontend IR computes the row stride from a frame slot (`T4 <-- V1 MUL StackLoc[-4]`) and nothing in the function's IR ever writes that slot, so every `q[i][j]` is addressed with an uninitialised stride. The program prints `1971210 2004` instead of `180 12024` **already at -O0**, and still with every gated pass disabled, so no optimization pass is involved: the defect sits in the frontend VLA-parameter handling that `gen_function_body` runs before it parses the body (line 1139). The only code in this pack that writes a row-size slot is `func_vla_arg_code`, and the parameter loop that reaches it (`func_vla_arg`) is where the pointer-to-VLA case is decided. This is the shape of the already-open `vla-pointer-param-bound-never-evaluated.md`; the deciding fact (which type flags and bound tokens the declarator gives a pointer-to-VLA parameter) lies in code not in this pack.

## Reproducer

```c
// target: gen_function_body - line 992 - condition 4 - pointer-to-VLA parameter row-size bound
#include <stdio.h>

static __attribute__((aligned(16))) int sum_pvla(int n, int m, int (*q)[m])
{
    int s = 0;
    int i;
    int j;
    for (i = 0; i < n; i++)
        for (j = 0; j < m; j++)
            s = s + q[i][j];
    return s;
}

static __attribute__((aligned(16))) int box_pvla(int n, int m, int (*q)[m])
{
    return q[1][2] * 1000 + q[n - 1][m - 1];
}

int main(void)
{
    int n = 3;
    int m = 5;
    int a[3][5];
    int i;
    int j;
    for (i = 0; i < n; i++)
        for (j = 0; j < m; j++)
            a[i][j] = i * 10 + j;
    printf("%d %d\n", sum_pvla(n, m, a), box_pvla(n, m, a));
    return 0;
}
```

* gcc, clang -O2, clang ASan+UBSan (correct): `180 12024`, exit 0.
* **tcc -O0 (wrong): `1971210 2004`, exit 0.** The judge stops at -O0, so -O1/-O2/-Os were not compared (verdict `o0`: wrong code at -O0, the -O passes are not the cause).
* `TCC_DISABLE_PASS` runs (all at -O0): `function`, `ra:function`, `ssa:function`, `flat:function`, and `<every gated pass>` — all still print `1971210 2004`. **No pass name makes -O1 correct.** Consistent with `o0`: the wrong code comes from a stage `TCC_DISABLE_PASS` cannot turn off (frontend lowering, parts of codegen).
* irexec names no pass ("None"). Note the tool counts VLA functions unsupported, so this may mean the functions were not exercised rather than that every pass kept the IR faithful.
* `-dump-ir-passes=all`: the suspect pass changed nothing visible / has no dump — there is no suspect pass.

IR the frontend wrote (irexec dump of `sum_pvla`, lines that matter; the dump runs 0000–0023 and ends at `RETURNVALUE`):

```
0008: V2 <-- #0 [ASSIGN]
0009: CMP V2,P1                       ; j < m
0015: T4 <-- V1 MUL StackLoc[-4]     ; i * row size, read from a frame slot
0016: T5 <-- P2 ADD T4               ; q + i*row size
0017: T6 <-- V2 SHL #2
0018: T7 <-- T5 ADD T6
0019: V0 <-- V0 ADD T7***DEREF***    ; s += q[i][j]
```

The dump contains **no `STORE` and no `TCCIR_OP_VLA_ALLOC`**: `StackLoc[-4]` is read, never written. A slot was allocated for it (the operand carries a frame offset), but the only code in this pack that writes such a slot is `func_vla_arg_code` (2085–2102: reserve `loc`, `arg->type.ref->c = loc`, evaluate the bound, `vpush_type_size(&arg->type.ref->type, &align); gen_op('*'); vset(vla_size_ctype(), VT_LOCAL|VT_LVAL, arg->type.ref->c); ... vstore();`).

IR after the pass irexec blames: none. `box_pvla`'s IR was not dumped; its wrong value is exactly what a row stride of 0 gives on this data (`q[1][2]` → `a[0][2]` = 2, `q[2][4]` → `a[0][4]` = 4, `2*1000+4` = 2004), while `sum_pvla`'s value is *not* explained by a stride of 0, so the two slots do not hold one common value — as expected of two uninitialised frame slots. (Inference from the printed numbers; `box_pvla`'s IR is missing.)

## Root cause

`source/backend/generators/function.c`, `func_vla_arg` (2148), called once from `gen_function_body:1139` before `gen_body_recovering()` (1145): the pointer case is decided at 2155–2157 and the saved-bound replay at 2159–2179, with `func_vla_arg_code` (2075) the only writer of a row-size slot (2083–2102).

**Missing condition:** a parameter whose outermost declarator is a pointer to a VLA row (`int (*q)[m]`) must have its row-size slot written from the bound `m` before the body is parsed, exactly as `int a[m]` gets it from `func_vla_arg_code`.

What the evidence does **not** decide, and where it must be checked:

* Whether the pointer test at 2155, the `arg->type.ref->type.t & VT_VLA` test at 2157, and `func_vla_arg_code`'s `arg->type.ref->vla_array_str` test at 2083 fire for `int (*q)[m]` depends on the `CType` flags and recorded bound tokens of the parameter's referred type. Those are set by the declarator/`post_type` code and by whatever fills `tcc_state->vla_param_exprs` / `vla_array_str` — none of that is in this pack. Check there which guard rejects this parameter, and whether the slot is allocated by `func_vla_arg_code:2085` or by the parameter setup (`tcc_ir_params_add`, `source/ir/gen/params.c`, body not shown).
* The program's header comment names `gen_function_body` line 992, which in the shown code is the `__attribute__((aligned(16)))` pad (`section_add` at 992–993). Nothing in the IR or the outputs ties the failure to that pad; the VLA-parameter call is 1139. The pad is not part of this root cause.

Reviewer's analysis, checked against the code, the IR and the outputs: Path 8 (pointer-to-VLA bound never evaluated) is the one the evidence supports, with the caveat above; it overstates the IR ("`LOAD_INDEXED`" — the dump uses MUL/ADD/SHL/`***DEREF***`, no `LOAD_INDEXED`, no `VLA_ALLOC`) and its claim that 2155/2157 "miss the converted outermost dimension" cannot be confirmed from the shown code. Paths 1, 2, 3, 4, 6 and 9 (ICF/alias, inline asm, cprop across a store through an address-taken parameter, volatile parameter, `region_merge` frame scopes, `alloca` bodies) are excluded: the program has no alias, no asm, no volatile, no switch and no `alloca`, and the failure is present at -O0 with every gated pass disabled, so no post-pass rewrite can be the cause. Paths 5 (late reopt replay) and 7 (a saved bound resolving to a later parameter) are unsupported too: no replay is involved at -O0 with all passes off, and the bound `m` names the parameter it belongs to with no shadowing later parameter.

## Regression lock

None.

## Likely fix

1. Make the bound of a pointer-to-VLA parameter's dimension reachable to `func_vla_arg`: record it (keyed on the referred `Sym`, next to `tcc_state->vla_param_exprs` / `vla_array_str`) where the declarator parses the inner dimension, so the existing replay at 2159–2179 evaluates it and `func_vla_arg_code` writes the slot. Cost: touches declarator/`post_type` code outside this pack, and needs tests for `int (*q)[m]`, a nested `int (*q)[m][k]`, and a bound naming a later parameter (so `vla-param-bound-binds-later-parameter` does not regress).
2. Alternatively, extend `func_vla_arg`'s loop to descend into a pointer parameter's referred array dimension and evaluate the bound there (the recursion at 2080–2081 already walks in, so the gap is reaching it with the bound tokens). Cost: a second evaluation path that must stay exclusive with the `dynamic` flag / `vla_param_exprs` replay (2154, 2172) or the bound is evaluated twice, duplicating the macro-replay sequence at 2163–2176; smaller blast radius than (1).

Not verified (no compiler change made).

**Fix complexity:** M

## Missing evidence

* `box_pvla`'s frontend IR (only `sum_pvla`'s was dumped). The judge's `--ir-dump` writes the frontend IR of each function, and `TCC_DUMP_FUNC=box_pvla` with `-dump-ir` on a debug build (function.c:1012–1023) would print that one function's IR; neither was run here.
* Which code allocates the row-size slot (`func_vla_arg_code:2085` vs. the parameter setup) and its frame offset. No listed tool prints frame allocation or slot provenance (`-dump-ir` / `-dump-ir-passes` print operands only; `TCC_IR_VERIFY` checks well-formedness only) — none does; it needs `source/ir/gen/params.c` read or a print added.
* The `CType` flags of the `int (*q)[m]` parameter and its referred type (`VT_VLA`? `vla_array_str`? an entry in `vla_param_exprs`?). No dump tool shows type flags; none of the listed tools gives it.
* `-O1/-O2/-Os` behaviour: the judge stopped at `o0` and did not compare them; the `TCC_DISABLE_PASS` runs shown were all at -O0. No listed tool changes that.
* irexec cannot cover these functions (VLA is counted unsupported), so no IR-exec run will name a pass here.

## Full program

```c
// target: gen_function_body - line 992 - condition 4 - pointer-to-VLA parameter row-size bound
#include <stdio.h>

static __attribute__((aligned(16))) int sum_pvla(int n, int m, int (*q)[m])
{
    int s = 0;
    int i;
    int j;
    for (i = 0; i < n; i++)
        for (j = 0; j < m; j++)
            s = s + q[i][j];
    return s;
}

static __attribute__((aligned(16))) int box_pvla(int n, int m, int (*q)[m])
{
    return q[1][2] * 1000 + q[n - 1][m - 1];
}

int main(void)
{
    int n = 3;
    int m = 5;
    int a[3][5];
    int i;
    int j;
    for (i = 0; i < n; i++)
        for (j = 0; j < m; j++)
            a[i][j] = i * 10 + j;
    printf("%d %d\n", sum_pvla(n, m, a), box_pvla(n, m, a));
    return 0;
}
```
