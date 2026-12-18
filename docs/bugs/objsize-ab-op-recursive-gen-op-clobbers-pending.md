# `-Warray-bounds`: `objsize_ab_op` static `pending_op` is clobbered by recursive `gen_op` calls

**Status:** open · **Severity:** wrong diagnostic (missing warning at `-Warray-bounds` and `-Warray-bounds=2`) · **Found:** 2026-12-16 (review of `source/frontend/gen/builtin/objsize.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`objsize_ab_op` stores the in-flight operator and operands in function-local `static` variables (`pending_op`, `a`, `b`, `inc_vr`). When `gen_op_impl` for a loop condition (`AB_COND`) invokes `gen_op` recursively — e.g. `gen_cast_s` narrowing/converting a `_BitInt(12)` counter to `unsigned _BitInt(16)` via `TOK_SHL`/`TOK_SAR`/`TOK_SHR` — the inner `objsize_ab_op(..., 0)` clears `pending_op = 0`, so the outer `objsize_ab_op(TOK_LE, 1)` returns early without setting `l->have_cmp = 1` and misses the out-of-bounds warning at every `-O` level.

## Reproducer
`out/t14_bitint_op_clobber.c` (`// diag: -Warray-bounds`, judge verdict `o0`; also `out/t17_lvl2_missed.c` at `-Warray-bounds=2`, verdict `o0`):
```c
// diag: -Warray-bounds
void test_bitint_op_clobber(void) {
  int a[5];
  for (signed _BitInt(12) i = 0; i <= (unsigned _BitInt(16))5; i++) {
    a[i] = (int)i; // expect-warning: above array bounds
  }
}
```
| compiler / level | output (`-Warray-bounds` / `-Warray-bounds=2`) |
|---|---|
| host (`gcc` / `clang`) | `5: warning: above array bounds` |
| `armv8m-tcc` `-O0`, `-O1`, `-O2`, `-Os` | *(no warning)* |

## Root cause
Pass: none (front end diagnostic, `source/frontend/gen/builtin/objsize.c`, every `-O` level).
`objsize_ab_op` (lines 1946-1964) keeps a single `static int pending_op`. During `gen_op(TOK_LE)`, `op.c:1336` calls `gen_cast_s(unsigned _BitInt(16))`, which reaches `cast.c:1372-1376` and calls `gen_op(TOK_SHL/SAR/SHR)`. That nested `gen_op` invokes `objsize_ab_op(op, 0)` and resets `pending_op = 0`, causing the outer `objsize_ab_op(TOK_LE, 1)` to exit at line 1962 without recording `l->cmp_res` and `l->have_cmp = 1`.

Missing condition: `objsize_ab_op` must preserve its pre-`gen_op_impl` state across recursive `gen_op` calls instead of using a single unstacked `static` record.

## Regression lock
none

## Likely fix
Save `objsize_ab_op`'s pre-op state in an automatic struct on the caller's stack (`gen_op`, just like `ObjOpHook oh` already used for `objsize_op_begin`/`objsize_op_end` at `op.c:931`) instead of `static` variables.

**Fix complexity:** S
