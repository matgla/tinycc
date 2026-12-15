# `-Wlifetime` `sc_find_loops`: misses a leak and warns a false leak when `i++` precedes `a[i] = ...` in the latch block

**Status:** open · **Severity:** correctness (false negative and false positive diagnostics under `-Wlifetime`) · **Found:** 2026-12-14 (review of `sc_find_loops`) · **Reported by:** Gemini 3.1 Pro (Antigravity)

## Summary
When analyzing a counted `for`/`while` loop that fills an array `a[i]` of owned pointers, `sc_find_loops` checks that the step `i += step` sits in the back-edge block `sb` jumping back to the loop header `hb` and that nothing writes `i` or accesses `a` elsewhere in the loop. However, it never checks that the step `s` follows all accesses to `a` inside `sb`. In `for (int i = 0; i < 3; ) { i++; a[i] = malloc(4); }`, the loop writes `a[1..3]`, leaving `a[0]` untouched, yet `sc_find_loops` computes `lo = 0, hi = 2` (`a[0..2]`).

## Reproducer
`/tmp/tinycc-review/lt_loops.yc` and `/tmp/tinycc-review/lt_loops_fp.yc`:
```c
#pragma yasc
void *?owned malloc(unsigned long n);
void free(drop void *?owned p);

void test_miss_a3(void) {
    void *?owned(free) a[4] = {nullptr, nullptr, nullptr, nullptr};
    for (int i = 0; i < 3; ) { i++; a[i] = malloc(4); }
    free(move(a[0])); free(move(a[1])); free(move(a[2]));
}

void test_false_pos_a0(void) {
    void *?owned(free) b[4] = {nullptr, nullptr, nullptr, nullptr};
    for (int i = 0; i < 3; ) { i++; b[i] = malloc(4); }
    free(move(b[1])); free(move(b[2])); free(move(b[3]));
}
```
Compiled with `./armv8m-tcc -Wlifetime -O0 -c`:
- `test_miss_a3`: compiles with **no** lifetime error (`rc=0`), silently missing the leak of `a[3]`.
- `test_false_pos_a0`: fails (`rc=1`) with `error: 'b[i]' leaks: it may still own memory at the end of its scope`, although `b[1..3]` are all freed and `b[0]` is null.

## Root cause
Pass: none (`-Wlifetime`). `source/ir/lifetime.c`, `sc_find_loops`, lines 12255-12303 and 12405-12415:
`sc_find_loops` accepts any back-edge block `sb` containing `s` (`i += step`), checks that `i` is not defined elsewhere in the loop (`12291-12296`) and that `touch` uses the matching index expression (`12300-12303`), and then sets `lo`/`hi` from initial `c0` and header condition `cond` (`12405-12415`) assuming every `touch` in `sb` happened *before* `s`.
It never checks whether an entry in `touch` inside block `sb` occurs at instruction index `> s` (`s` precedes the array access).

Missing condition: every access to the tracked array in `sb` must precede the step instruction `s` (or accesses after `s` must adjust the accessed index by `+step`).

## Regression lock
none.

## Likely fix
In `sc_find_loops` (`lifetime.c:12300-12303`), reject candidate step `s` if any `touch[3 * t]` for the tracked array lies in block `sb` at instruction index `> s` (or account for pre-increment offset when computing `lo`/`hi` and snapshotting at `s`).

**Fix complexity:** S
