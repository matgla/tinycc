# `sizeof(struct After)` after a file-scope `#pragma pack(pop)` is 6 instead of 5 at -O1/-O2/-Os

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (local review pipeline) · **Reported by:** qwen4-35b-a3b (report, reproducer) + qwen3.8-flash-next (analysis)

## Summary

`r2_1.c` prints three compile-time constants. gcc, clang with ASan/UBSan and `tcc -O0` print `8 5 6`; `tcc -O1`, `tcc -O2` and `tcc -Os` print `8 6 6`. Only the second value differs — `(int)sizeof(struct After)`, the struct declared *after* the file-scope `#pragma pack(pop)`. The third value, `f(0)`, is 6 in every run, so `struct Q` inside `f` is laid out the same way in the correct and the wrong builds.

For `struct { int a; signed char b; }` the size is 8 under the default packing, 5 under `pack(1)` and 6 under `pack(2)`, so the 5 → 6 change says the packing in effect at `struct After` is one pack-stack level deeper at -O1/-O2/-Os than at -O0. (Inference from the sizes and the pragma text; no dump shows the pack stack.)

The divergence is not in an IR pass. irexec blames no pass; the frontend IR of `f` is already `V0 <-- P0 ADD #6`, i.e. the value that is right in every run; `-dump-ir-passes=all` shows no section that changes anything; and no `TCC_DISABLE_PASS` setting makes -O1 correct — `tccpp`, `ra:tccpp`, `ssa:tccpp`, `flat:tccpp`, and every gated pass at once all still print `8 6 6`. The differing quantity is a constant the front end types while parsing `struct After`, so the wrong packing is already present before the passes run. Which marker is applied late, dropped, or replayed out of order is **not** established by the evidence in hand.

Checking the analysis's six paths against the code, the IR and the outputs: only Path 2 concerns pack state. Paths 1 and 5 need a `constexpr`/yasc declarator name, and the program has no `constexpr` and no yasc dialect pragma. Path 4 changes only which warnings are quiet, and no warning is compared. Path 6 (`file->line_num = tokc.i` at 8332 with `file == NULL`) would crash the compiler, and it compiles cleanly at every -O level. Path 3 needs a captured deferred-lexer-error marker, and the program produces no lexer error. Path 2 is also wrong as written: for a pack kind the term `s1->save_body_jmp` at 8341 is always true (`(tokc.i >> 16) != TCC_PCH_REPLAY_ERROR`), so the capture test reduces to `pp_pragma_capture` being non-NULL; `save_body_jmp` steers error markers only.

## Reproducer

Full source in `## Full program`; the parts that matter:

```c
#pragma pack(push, 1)                                  /* line 7  */
__attribute__((noinline)) int f(int x)                /* line 8  */
{
    _Pragma("GCC diagnostic ignored \"-Wunused-variable\"");  /* line 9 -> next():8461 */
#pragma pack(push, 2)                                 /* line 10 */
    struct Q { int a; signed char b; };
    int n = (int)sizeof(struct Q) + x;
    return n;
}
#pragma pack(pop)                                     /* line 17 */
struct After { int a; signed char b; };              /* line 19 */
```

Run as the pipeline does (Cortex-M33 under QEMU):

| build | output |
|---|---|
| gcc, clang with ASan/UBSan, `tcc -O0` | `8 5 6` (correct) |
| `tcc -O1`, `tcc -O2`, `tcc -Os` | `8 6 6` (wrong) |

IR the passes see, from the dumps (shortened to the relevant lines):

```
=== irexec: f as the frontend wrote it ===
0000: V0 <-- P0 ADD #6
0001: T1 <-- V0 [LOAD]
0002: RETURNVALUE T1
```

IR after the pass irexec blames: none — irexec names no pass. `-dump-ir-passes=all`: no section shows a change ("the suspect pass changed nothing visible, or it has no dump"). Nothing was dumped for `main`, the function that prints the differing constant, so the dumps contain no line that shows the defect; they only show that `f` is unchanged by any pass and is correct in both builds.

`TCC_DISABLE_PASS` runs: `tccpp`, `ra:tccpp`, `ssa:tccpp`, `flat:tccpp` and all gated passes together — every one still prints `8 6 6`. **No pass name makes -O1 correct.**

## Root cause

`source/frontend/tccpp.c`, `next()`, the deferred-pack branch at 8335-8356: the capture test at 8341, the capture append at 8345 (`tok_str_add2(pp_pragma_capture, TOK_PACK_REPLAY, &tokc)`), the immediate apply at 8352 (`pp_apply_pack_replay`, 3258-3292, which is the only shown code that moves `s1->pack_stack_ptr`). The `_Pragma` operator on line 9 of the program reaches `next()`'s `check_pragma` at 8458-8461 and `handle_pragma_operator` (8218-8304), whose real-compile path saves `macro_ptr`/`macro_stack`, NULLs them (8283-8284) and runs `pragma_parse` on a private `:pragma:` buffer (8291-8297) before `goto restart`.

Missing condition: a `#pragma pack` marker read while `f`'s body is being saved must reach `s1->pack_stack_ptr` exactly once, in source order relative to the file-scope `#pragma pack(pop)` at line 17, and 8341 takes the capture-vs-apply decision for pack kinds from `pp_pragma_capture` alone.

What the evidence does **not** show, and what must be checked in code that is not in this pack:

- Where `pp_pragma_capture` is set and cleared, and where the markers it collected are applied or replayed. The only shown producers/consumers are the append at 8345 and `tcc_lex_error_deferred` (`source/frontend/gen/core/recover.c:659-674`), which writes error markers only; nothing shown applies a *captured pack* marker.
- Where `s1->save_body_jmp` is set (`skip_or_save_block`, named in the comment at 8339 but not shown), and whether it is true while `f`'s body is read at -O1.
- `pragma_parse`, which turns both the `#pragma pack` directives and the `_Pragma` operand into their effect; not shown.
- Whether any pack marker is on the macro stack when line 8461's `goto restart` runs, i.e. whether the `macro_ptr = NULL` window at 8283-8284 is on the path at all.

Also corrected from the analysis: `pp_pack_captures++` at 8347-8348 counts markers whose kind is numerically below `TCC_PCH_REPLAY_YASC`, and the comment at 8346 says only that yasc is not pack state; the numeric order of `TCC_PCH_REPLAY_*` is not in the pack, so it cannot be checked here. The program produces no `TCC_PCH_REPLAY_ERROR` marker, and nothing shown ties that counter to a struct's size, so Path 3 is not a candidate for this output without more code.

## Regression lock

None.

## Likely fix

- **Option A — phase the pack markers like the error markers.** At 8341 require the body actually being re-saved for pack kinds too (capture only when `pp_pragma_capture && s1->save_body_jmp`, otherwise apply now at 8352). Cost: every saved body's pack markers change phase, so PCH replay, the `pp_pack_captures`-sized spill and the saved-body state handling have to be re-checked (`docs/bugs/deferred-body-ignores-option-pragma.md` shows that area is already delicate).
- **Option B — flush the capture where it is cleared.** Keep 8341 as it is and apply the collected pack markers, in source order, at the site that clears `pp_pragma_capture`, so the file-scope state cannot miss the body's `pop`. Cost: needs that (not-shown) flush site, and a guarantee that the flush stays ahead of any file-scope declaration; plus -O0/-O1 agreement tests.

Not verified (no compiler change made).

**Fix complexity:** M

## Missing evidence

- The frontend IR of `main`, which holds the differing constant: not obtained — every dump given covers `f` only. `scripts/review_pipeline.py eval --ir-dump` writes the frontend IR of each function and is the tool that would give it; `-dump-ir` also has it, but its sections do not name the function.
- The pack-stack state while `f`'s body and `struct After` are parsed (which markers were captured, which applied, when the capture was flushed): no listed tool shows preprocessor state. `TCC_IR_VERIFY` checks IR well-formedness only, and the `tests/unit/arm/armv8m` tests build IR by hand with no preprocessor, so none of them can produce it; it needs an instrumented build or a read of `pragma_parse` and the capture/flush sites, which are not in the pack.
- The numeric values and order of `TCC_PCH_REPLAY_*`, and the declarations of `pp_pragma_capture`, `pp_pack_captures` and `s1->save_body_jmp`: not in the pack, and no listed tool prints them.
- Whether irexec's "None" means "no pass changes behaviour" or "not covered": the program's only call is the variadic `printf`, which irexec counts unsupported. A variant that returns the three sizes instead of printing them through a variadic call, run under `irexec` (`TCC_IR_EXEC=N`, `TCC_IR_EXEC_DUMP=1`), would settle it; nothing else does.
- Whether the `_Pragma` operator on line 9 is needed at all (the pipeline targeted line 8461): not run. The judge (`scripts/review_pipeline.py eval`) on a reduced program with that line deleted would say whether the wrong output survives, but not why.
- What `TCC_DISABLE_PASS=tccpp` actually gates: the runs cannot tell, since the output is unchanged; the "front end, not a pass" conclusion rests on the constant being frontend-computed, on irexec blaming no pass, and on all gated passes being off without effect.

## Full program

```c
// target: next - line 8461 - a _Pragma operator reaches restart while an unmatched #pragma pack inside a saved body tests apply-vs-capture order
#include <stdio.h>
#include <stddef.h>

struct Plain { int a; signed char b; };

#pragma pack(push, 1)
__attribute__((noinline)) int f(int x)
{
    _Pragma("GCC diagnostic ignored \"-Wunused-variable\"");
#pragma pack(push, 2)
    struct Q { int a; signed char b; };
    int n = (int)sizeof(struct Q) + x;
    return n;
}
#pragma pack(pop)

struct After { int a; signed char b; };

int main(void)
{
    printf("%d %d %d\n",
           (int)sizeof(struct Plain),
           (int)sizeof(struct After),
           f(0));
    return 0;
}
```
