# `asm goto` with outputs: the output is stored only on the fall-through path, not when the asm jumps to a label

**Status:** ready to verify · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-07 (Sonnet review of `asm_instr`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GCC (11+) and clang make `asm goto` outputs valid on the label edges as well as on fall-through. tcc emits the
ASM_OUTPUT stores after INLINE_ASM only, on the fall-through path; when the asm branches to a label, the C variable
keeps its old value.

## Reproducer
```c
#include <stdio.h>
#ifdef __arm__
#define SETJ "mov %0, #5\n\tb %l[L]"
#else
#define SETJ "movl $5, %0\n\tjmp %l[L]"
#endif
__attribute__((noinline)) int f(int a)
{
  int x = a;
  asm goto(SETJ : "=r"(x) : : : L);
  return x + 100;
L:
  return x;
}
int main(void) { printf("%d\n", f(1)); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `5` |
| tcc -O0, -O1, -O2 | `1` |

-O0 code of `f`: `mov r4, r0` (x = a); asm `mov.w r0, #5; b.w L`; then `mov r4, r0` (the output store) on the
fall-through only; the label block returns the old r4.

Judge verdict `o0` (out/g1.c). out/g2.c is the global form (`"=r"(G)`): hosts `5`, tcc -O0 and -O1 `0`; the
`ldr r3, =G; str r0, [r3]` store sits after the branch.

## Root cause
Pass: none (front end IR emission).
- source/frontend/tccasm.c:2228-2230: the ASM_OUTPUT markers are emitted once, after `tcc_ir_put_inline_asm`; the label
  edges recorded at 2082-2097 leave from the INLINE_ASM, before them.
Missing condition: each `asm goto` label edge must carry the output stores too (or outputs must be rejected/diagnosed
with labels).

## Regression lock
none

## Likely fix
For an `asm goto` with outputs, route each label through a per-edge stub that performs the output stores before jumping
to the user label (what GCC does), or emit the outputs once at a join the label edges also pass through.

**Fix complexity:** M

## Fix (ready to verify)

- Problem: `asm_instr` (source/frontend/tccasm.c) named every label edge after the user label itself, and the only
  output stores tcc makes are the `asm_gen_code(…, is_output=1)` copy after the asm body in `tcc_asm_emit_inline` —
  on the fall-through path. A branch the asm makes to one of its labels therefore reached the label with the stores
  still ahead of it. Nothing in the IR shows the difference: `TCCIR_OP_ASM_OUTPUT` is a liveness marker and emits no
  code, which is why no pass bisector reported it.
- Change: for a label the asm text names with `%l` and a statement that has outputs, the edge is no longer the label.
  `asm_instr` gives it a name of its own (`LGo.N`) and gives the label a name the stub can branch to (`LGt.N`);
  `tcc_asm_emit_inline` lays out after the asm body a jump over the per-label stubs, then the stubs:

  ```
      <asm body>  b <stub_k>      (the user's own branch, %l[L])
      b <join>                    (fall-through)
    <stub_k>: <output stores>  b <label_k>
    <join>:   <output stores>     (the C code after the statement)
  ```

  so an edge that ran the asm runs its stores too. `asm_text_reaches_label` keeps the old layout for a label the text
  never names: nothing can branch to it, and a statement with no stub emits exactly what it emitted before. Each stub
  repeats the stores with the backend's `mov`/strldr caches reset, so the fall-through copy cannot make this one drop.
- Test: tests/ir_tests/1008_asm_goto_output_jump_edge.c (fails on the unfixed compiler at -O0, -O1, -O2 and -Os;
  passes on the fixed one at all four): the report's `f`, the fall-through `g`, the report's global form `h`, the join
  `k` whose other path never runs the asm, `m` with two labels of one asm, `n` with one `%l`-named and one unnamed
  label.
- Code size: no change. `bench/finish.py` and `bench/optdiff.py` against `bench/codesize-base.csv`:
  -O1 7291260 → 7291260, -O2 6215960 → 6215960, -Os 6055194 → 6055194 (+0, smaller 0, bigger 0 at every level);
  `no function grew`. The corpus's `asm goto` statements with outputs (the GCC torture `asmgoto-*.c`, `pr100519.c`,
  `pr125545.c`) have empty bodies and name none of their labels, so they get no stubs — an earlier version that
  stubbed every label edge grew `asmgoto-2.c:foo`, `pr100519.c:foo` and `pr125545.c:b` by one branch each, which the
  `%l` test removes. Suite: 19806 passed, 201 skipped, 2 xfailed (the two pre-existing xfails); golden IR ok; the
  ASan + LSan run of the same suite clean.
- Not covered: nothing known. The classic non-IR tail of `asm_instr` (its `asm_gen_code(…, 1, …)` after the asm body)
  has the same shape, but `asm_instr` is only called for a statement, and a function body always has `tcc_state->ir`
  set (`gen_function`, `gen_function_check_only`), so no program reaches it with labels; naming a label literally in
  the asm text instead of through `%l` (`b lab`) is a link error (`undefined symbol 'lab'`), not a silent miss.
