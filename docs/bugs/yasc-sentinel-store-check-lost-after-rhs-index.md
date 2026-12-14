# A [:0] slice's terminator check is lost when the right side indexes another [:0] slice

**Status:** open · **Severity:** correctness (missing safety trap: the terminator is overwritten) · **Found:** 2026-12-08 (Sonnet review of `yasc_sentinel_store`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`slice_index` keeps one `sentinel_note`. Any later index of a non-const `[:0]` slice replaces it before the pending
store reaches `vstore`. `yasc_sentinel_store` then finds that `same_lvalue` fails and returns without a check, so a
non-zero is stored at `d[d.len]`.

## Reproducer
```c
#pragma yasc
module m;
int printf(const char *, ...);
export public { int main(void); }
__attribute__((noinline)) static void put([:0]char d, [:0]const char dummy, [:0]char s, unsigned i) { d[i] = s[0]; }
int main(void)
{
  char a[] = "ab";
  char b[] = "xy";
  printf("go\n");
  put(a[0:2:0], "q", b[0:2:0], 2);
  printf("%d\n", a[2]);
  return 0;
}
// expect: go
// expect-rc: 1
```
| | output |
|---|---|
| expected (`// expect:` lines) | `go`, then a trap (rc 1) |
| tcc -O0, -O1, -O2, -Os | `go`, `120`, rc 0 |

Judge verdict `o0` (`out/rhs.c`); the other levels were run on QEMU (`tcc_run`) and print the same. The fault is in
the front end, before any optimization pass (no pass involved).

Same cause, also judged `o0`, the same output at every level (programs in `out/`):
- `out/chain.c`: `d[i] = s[0] = c;` prints 122
- `out/compound.c`: `d[i] += s[0];` prints 120
- `out/nest.c`: `d[d.len] = ({ char t = s[s.len]; t + 1; });` prints 1

Control `out/ctl.c` (`d[i] = c;`) traps.

## Root cause
Pass: none (front end, every level).
`source/frontend/gen/expr/yasc_slices.c`: `slice_index` (lines 434-437) overwrites the single `sentinel_note`;
`yasc_sentinel_store` (line 365) treats a mismatch as "not a [:0] element".
Missing condition: the note of the element being stored into must still exist when its store is made, whatever
`[:0]` elements were indexed in between.

## Regression lock
None. `tests/ir_tests/yasc_slice_cases.c` (`sentinel_overwrite*`, `sentinel_bump`) has no store whose right side
indexes a `[:0]` slice.

## Likely fix
Keep all of the function's notes (a growable array, cleared by `yasc_sentinel_reset`) and look up `vtop[-1]` among
them with `same_lvalue`.

**Fix complexity:** S
