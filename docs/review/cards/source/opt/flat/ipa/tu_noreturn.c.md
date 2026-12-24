# source/opt/flat/ipa/tu_noreturn.c

## `tcc_ir_tu_propagate_noreturn_to_callers`

- hash: cdc0469309
- status: draft
- report: noreturn-collapse-publishes-noreturn-on-shared-function-type.md
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Flags callers with preserved tokens (`func_keep_tokens_for_noreturn`) for end-of-TU recompilation (`func_late_reopt = 1`) when a callee is newly known `func_noreturn`, or when the caller returns `void`, has no `body_elide_blocker`, and every callee in `e->calls` is at least `TCC_FUNC_PURITY_PURE`.

**Needs.**
1. Only callers whose tokens were preserved (`func_keep_tokens_for_noreturn`) and not yet flagged (`!func_late_reopt`) are flagged.
2. `callee->type.ref->f.func_noreturn` is set only on a noreturn callee's own function type, not a shared `type.ref`.
3. When flagging a `void` caller for pure-callee body elision, no unlogged side effect (`body_elide_blocker` or indirect call) is lost on recompilation, and `tcc_ir_lookup_func_purity` keys on a unique token (`func_cache_token`).
4. Recompiling a flagged caller via `gen_late_reopt_functions` preserves the caller's semantics (no stale pragma/VLA-bound/static-local replay bugs).

**Checked by.**
1. Lines 28-31 check `func_keep_tokens_for_noreturn` and `!func_late_reopt`.
2. Line 40 checks `callee->type.ref->f.func_noreturn && !tu_symset_contains(&e->noreturn_known, callee)`; NOTHING guards against shared `type.ref` (`noreturn-collapse-publishes-noreturn-on-shared-function-type.md`).
3. Line 45 checks `!e->body_elide_blocker` and `VT_VOID`; lines 48-57 require all `e->calls` to have `tcc_ir_lookup_func_purity(tcc_state, func_cache_token(other)) >= TCC_FUNC_PURITY_PURE` (`func_cache_token` returns `0` for nested functions). Indirect calls set `writes_unknown` (not `body_elide_blocker`), which triggers harmless recompile where `body_essential` still keeps `FUNCCALL*` via indirect callee (`!callee`).
4. Delegated to `gen_late_reopt_functions` (`emit.c`), which clears `func_late_reopt` at line 398 after recompile.

**Tried.**  `out/a13_noreturn_prop.c` and `out/a13b_noreturn_prop.c` (forward-declared `dead_later` and `pure_later` + `static inline` pure callee, `same`; 22 of 29 lines covered).

**Open.**  Indirect calls in `void` callers (`writes_unknown` without `body_elide_blocker`) still trigger a redundant `func_late_reopt = 1` recompile if all direct callees in `e->calls` are pure, which could expose existing `gen_late_reopt_functions` replay bugs (e.g., `late-reopt-duplicates-static-local.md`).
