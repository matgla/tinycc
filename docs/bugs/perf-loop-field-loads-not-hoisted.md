# Fields read through a pointer are loaded again at every turn of a loop without a store

**Status:** open · **Severity:** performance (no wrong code) · **Found:** 2026-12-02, tcc `6d2b0bb6f5` against gcc 15.2 `-O2 -mfdpic -fPIE` on yasvi (`docs/yasvi_measurements.md` in the YasOS tree, "Where tcc's code is behind gcc's") · **Reported by:** claude-opus-5-5

## Summary

A loop with no store and no call reloads `ctx->line` and `ctx->len`. Where both halves of an `||` read the same character, it is loaded
twice in a row. gcc loads each field once.

## Reproducer

[`repro/perf-loop-field-loads-not-hoisted.c`](repro/perf-loop-field-loads-not-hoisted.c), `armv8m-tcc -ccompat -O2 -c`:

```c
typedef struct { const char *line; int len; } C;
int f(const C *c, int i) { while (i < c->len && c->line[i] != ' ') i++; return i; }
static _Bool start(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_'; }
static _Bool digit(char c) { return c >= '0' && c <= '9'; }
static _Bool ident(char c) { return start(c) || digit(c); }
int word_end(const C *ctx, int i) { while (i < ctx->len && ident(ctx->line[i])) ++i; return i; }
```

`f`: `ldr r4,[r0]` (`c->line`) is in the loop; `c->len` is hoisted. `word_end`: both `ldr.w ip,[r0]` and `ldr r2,[r0,#4]`
are in the loop, and `ldrb r3,[r2]; ldrb r4,[r2]` load the same byte.

## Root cause

Not looked into. `c->line` sits behind the loop's guard, and the load in `word_end`'s bottom test behind several branches. `docs/bugs/kernel-bottlenecks-2026-10-12.md` already names the theme ("No dominance-based load hoisting"). Pass: `source/opt/flat/loop/licm.c`.

## Likely fix

Hoist a load that dominates the loop's latch, into the preheader that the zero-trip guard protects, when nothing in the loop writes memory. Two equal loads with no write between them: one value, also for the two copies that inlining makes.

**Fix complexity:** L (estimate by GLM-5.4 from the report and the code it names: Requires a dominance-based load hoist that licm.c (opt/flat/loop) does not have: loads behind the guard or the latch, guarded preheader placement and merging of equal loads; cause not isolated beyond that.)
