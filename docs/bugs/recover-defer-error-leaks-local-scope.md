# Recovering from an error inside a `defer` body leaks `local_scope` and swallows the next declaration's first token

**Status:** open · **Severity:** wrong diagnostic (false follow-on errors) · **Found:** 2026-12-16 (review of `recover_restore`) · **Reported by:** Antigravity, 2026-12-16

## Summary
When an error occurs inside a yasc `defer` body (replayed by `defer_replay` via `replay_body_recovering` -> `recover_call` with `RECOVER_INLINE`), `block(0)` enters a compound scope (`++local_scope`), and `recover_restore` does not restore `local_scope` to `r->local_scope` (nor pop `local_stack` / save-restore `local_scope` in `defer_replay`). `local_scope` stays elevated by one (or more for inner `{}` blocks). At the enclosing function's closing `}`, `prev_scope` decrements `local_scope` to a nonzero value, so `block.c:977` calls `next()` and consumes the first token of the following top-level declaration at `-O0` (where the function is parsed immediately rather than deferred).

## Reproducer
`out/rec_defer_scope3.c` (`// diag: -Wno-missing-prototypes`):
```c
#pragma yasc
void f(int x) {
  if (x) {
    defer {
      int a = undef_var;
    }
  }
}
struct R { int x; };
```

| build | output |
|---|---|
| `armv8m-tcc -c -O0 -Wno-missing-prototypes` | `rec_defer_scope3.c:6: error: 'undef_var' undeclared` / `10: error: type defaults to int` / `10: error: function definition expected` |
| `armv8m-tcc -c -O1/-O2/-Os -Wno-missing-prototypes` | `rec_defer_scope3.c:6: error: 'undef_var' undeclared` |

(Also `out/rec_defer_scope2.c` with `void g(void) {}`: `-O0` swallows `void` and emits the false `11: error: function might return no value: 'g'`.)

## Root cause
Pass: none (front end, error recovery).
`source/frontend/gen/core/recover.c:194-291` (`recover_restore`) and `source/frontend/gen/stmt/defer.c:174-208` (`defer_replay`): `recover_save` saves `r->local_scope = local_scope` (line 142), and `recover_resume` / `tccgen_decls_recovering` / `call.c:3287-3288` restore `local_scope` and pop `local_stack`, but `recover_restore` does not restore `local_scope` (nor does `defer_replay` save/restore `local_scope` and `local_stack`). Because `local_scope` remains nonzero at the enclosing function's `}`, `source/frontend/gen/stmt/block.c:977` executes `next()` past the `}` and eats `struct` on line 10.
Missing condition: `local_scope` and `local_stack` must be restored to the recovery point's scope level when an inner `RECOVER_INLINE` (or `RECOVER_STRUCT`) recovery unwinds out of compound blocks.

## Regression lock
none

## Likely fix
Save `r->local_stack = local_stack` in `recover_save` (or save/restore `local_scope` and `sym_pop(&local_stack, saved_local, 0)` in `defer_replay`), and restore `local_scope = r->local_scope` in `recover_restore` (before `recover_resume` updates it for `RECOVER_BODY`) and pop `local_stack` in `RECOVER_INLINE` / `RECOVER_STRUCT` recovery.

**Fix complexity:** S
