# yasc: slicing in a static initializer skips every bounds and terminator check

**Status:** open · **Severity:** correctness (missing diagnostic: an out-of-bounds slice is built silently) · **Found:** 2026-12-11 (Sonnet review of `slice_of`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`slice_of` emits its checks (b <= len, a <= b, base[b] == 0 for `[a:b:0]`) through `fe_trap_if`, which in code that
is not generated (`nocode_wanted`: a static initializer) just pops the condition. `make_slice` then builds the
constant slice anyway. In a function the same slices trap at run time; in a static initializer `garr[2:9]` on a
6-element array, `garr[4:2]` and `gz[0:2:0]` with `gz[2] != 0` are accepted with no diagnostic, although a, b and
the length are all compile-time constants.

## Reproducer
`out/s5.c`:
```c
#pragma yasc
module m;
int printf(const char *, ...);
export public { int main(void); }
static const int garr[6] = {1, 2, 3, 4, 5, 6};
static const []const int bad = garr[2:9];   /* runs 7 elements past index 2 of a 6-element array */
static const []const int back = garr[4:2];  /* a > b */
int main(void) { printf("%u\n", bad.len); printf("%u\n", back.len); return 0; }
```
`out/s6.c`: `static char gz[3] = {'a','b','c'}; static const [:0]const char bad = gz[0:2:0];` (gz[2] is 'c').

| build | s5 | s6 |
|---|---|---|
| expected (yasc) | compile error (the run-time form traps) | compile error |
| tcc -O0, -O1 (QEMU) | `7`, `4294967294` | `2` (a `[:0]` slice with no zero at its end) |

The judge's `o0` on s5 comes from its stated output listing only the first line; the defect is that both programs
compile at all.

## Root cause
Pass: none (yasc front end, every level).
- source/frontend/gen/expr/yasc_slices.c:515-525 (`slice_of`): the b/len and a/b compares go to `fe_trap_if`;
  541-552: the terminator test likewise.
- source/frontend/gen/op/ubsan.c:857-865 (`fe_trap_if`): `if (nocode_wanted || !tcc_state->ir) { vpop(); return; }`
  drops the condition, even when it folded to a constant 1.

Missing condition: a check whose condition is a known constant true must be a compile-time error (in a static
initializer there is no run time to trap at).

## Regression lock
none

## Likely fix
In `fe_trap_if` (or in `slice_of` before calling it): if the condition is `VT_CONST` and non-zero, `tcc_error`
("slice out of bounds"); for `[a:b:0]` with a constant base in a static initializer, read the initializer element at
b or reject the form.

**Fix complexity:** S
