# -Wlifetime: `&y` given to an inlined callee's `out T *?owned *` parameter is a false error at -O1 and up

**Status:** open · **Severity:** correctness (checker false positive, differs between -O levels) · **Found:** 2026-12-09 (Opus verification of the Sonnet review of `tcc_ir_lt_inline_mark`) · **Reported by:** claude-opus-5-5 (program and verification)

## Summary
A small `static` (or `inline`) function with an owned out-parameter, called with the address of an owned local, is
accepted at -O0 and when not inlined, but once -O1's small-function inlining expands it, the check says the address of
`y` "goes where it may be written" and stops following `y` (an error under `#pragma yasc`). docs/checks.md wants the
same answer at every -O.

## Reproducer
`out/o2.c`:
```c
// diag: -Wlifetime
#pragma yasc
char *?owned malloc(unsigned long n);
void free(drop void *?owned p);
static inline void put(out char *?owned *slot, char *?owned v) { *slot = move(v); }
void f(void);
void f(void)
{
  char *?owned y = nullptr;
  put(&y, malloc(8));
  free(move(y));
}
```
| | diagnostics |
|---|---|
| expected (as -O0) | none |
| tcc -O0 -Wlifetime | none |
| tcc -O1 / -O2 / -Os -Wlifetime | line 10: error: the address of 'y' goes where it may be written: the lifetime check does not follow 'y' (judge `hit`) |
| tcc -O1 -fno-inline-small-functions | none |
| `put` only declared (`void put(out char *?owned *, char *?owned);`), -O1 | none |

The same with `static void put(...)` (no `inline`) and with an external definition in the same file: the
small-function inliner (opt_inline_small, -O1 and up) expands it either way.

## Root cause
Pass: inline-small-functions (option `-fno-inline-small-functions` makes it pass). source/ir/lifetime.c, the address
prepass of the -Wlifetime check, lines 6535-6561: a temp holding `&y` is accepted (`outok[v] |= 1`) only when it goes to
a FUNCPARAMVAL of a known call whose parameter is `outown`/`tborrow`/`keep`, or (lines 6548-6555, "the same bound to an
inlined callee's read-only parameter") when it is assigned to an inlined parameter variable without LTV_MUT. The
inlined `slot` is a `char *?owned *` that is not const, so it has LTV_MUT (line 166) and the address counts as escaping
(`outok[v] |= 2`); lines 6566-6577 then mark `y` untracked and print the error. (The lines are read from the source; the
disabling run shows only that inlining is the trigger.)

Missing condition: an address bound to an inlined callee's owned out-parameter (what `outown` means for a real call)
must be accepted like the call path, with the callee body's store through it followed as the write into `y`.

## Regression lock
none

## Likely fix
At 6548-6555 also accept an inlined parameter whose declared type is an owned out-parameter (record `outown` for the
inlined parameter in lt_vars, as IRLtCall does for calls), and make the body's `*slot = v` store count as the write of
`y` (the not-inlined call writes it at the call: lt_instr's `outown_out` branch).

**Fix complexity:** M
