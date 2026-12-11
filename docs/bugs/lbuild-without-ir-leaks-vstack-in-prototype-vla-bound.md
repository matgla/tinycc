# A 64-bit operation in a prototype's array bound (`int a[n + 1LL]`) stops with "vstack leak"

**Status:** open · **Severity:** internal compiler error · **Found:** 2026-12-07 (Sonnet review of `tcc_ir_gen_i`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A parameter's VLA bound in a prototype is parsed with `nocode_wanted` set and no IR (`tcc_state->ir == NULL`,
file scope). An `int` operand combined with a `long long` constant is widened by `gen_cast`, which splits it and
rebuilds it with `lbuild`. `lbuild` does all its work inside `if (tcc_state->ir)` and has no other path: with no
IR it returns with both 32-bit halves still on the value stack instead of one. The extra entry stays to the end of
the declaration and `check_vstack` reports it.

## Reproducer
```c
void p(int n, int a[n + 1LL]);
```
| | result |
|---|---|
| gcc -std=gnu2x, clang | accepted |
| tcc -O0, -O1 | `error: internal compiler error: vstack leak (1)` |

Also fails: `n*1LL`, `n*2LL`, `n*1ULL`, `n+0LL`, and the same bound in a definition
(`void p(int n, int a[n*1LL]) {}`). Compile: `1LL*n` (the constant is cast, not `n`), `(long long)n`, `n<<1LL`, `n*1`,
and the bound in a local `int (*a)[n*1LL];` (IR present). Original program: `arith__tcc_ir_gen_i/out/ice_proto_ll.c`.

## Root cause
Pass: none (frontend value stack).
- source/frontend/gen/value/longlong.c:224-329 (`lbuild`): line 232 `if (tcc_state->ir) { ... vpop(); return; }`;
  with `tcc_state->ir == NULL` (or with an operand that is neither a vreg nor a constant) the function falls off the
  end without the `vpop()`, so the stack grows by one.
- Reached from source/frontend/gen/type/cast.c:1224 (`gen_cast`, int -> long long), called from `gen_op_impl` for
  the left operand.
Confirmed with gdb on the release binary (watching `vtop`): after `gexpr()` of the bound in `post_type`
(source/frontend/gen/decl/declarator.c:577-581) the stack holds more entries than the one bound value; `lbuild` is
entered and leaves the depth unchanged.
Missing case: `lbuild` with no IR.

## Regression lock
none

## Likely fix
Give `lbuild` a non-IR path that does what the old code did: combine the halves (a constant when both are
constants, otherwise any value of type `t`) and `vpop()` one entry, so the stack shrinks by one on every path.

**Fix complexity:** S
