# frame_word_copy merges two arrays although a call inside the run overwrites the source

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (review of frame_find_word_copies) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A call's pointer argument is pushed (`PARAM0[call_0] Addr[S]`) before a word copy `D = S`, and the call runs after it.
`frame_word_copy_sound` walks [lo, hi] and finds accesses by each instruction's own operands. The CALL names no
frame object and its PARAM is outside the run, so the call's write of S is not seen. S and D get the same bytes,
the copy is deleted, and the call overwrites D.

## Reproducer
`out/m4.c` (also `out/m2.c` with memset, `out/m3.c` with a source filled by a loop):

```c
#include <stdio.h>
#include <string.h>
int g[4] = {11, 22, 33, 44};
int h[4] = {55, 66, 77, 88};
__attribute__((noinline)) void f(int i, unsigned n)
{
  int s[4], d[4];
  memcpy(s, g, n);
  memcpy(s, h, (d[0] = s[0], d[1] = s[1], d[2] = s[2], d[3] = s[3], n));
  printf("%d %d %d %d\n", d[i], d[i + 1], d[0], d[3]);
}
int main(void) { f(1, sizeof g); return 0; }
```

| build | output |
|---|---|
| hosts, tcc -O0 | `22 33 11 44` |
| tcc -O1 | `66 77 55 88` |
| tcc -O2, -Os | `22 33 11 44` (judge saw no difference) |

m2.c: want `22 33`, -O1 `0 0`. m3.c: want `22 33`, -O1 `66 77`.
With `TCC_DISABLE_PASS=frame_word_copy`, m2.c, m3.c and m4.c print the host output at -O1.

## Root cause
Pass `frame_word_copy`, `source/ir/frame.c`: `frame_word_copy_sound` (lines 1895-1935), reached from
`frame_find_word_copies` (lines 2309 and 2330; the widening at 2322-2327 can extend `hi` to the call, where S's
event is recorded; the mechanism is by reading). Line 1900 rejects a call only when D is escaped. `frame_insn_touches` (line 1918) looks only at
the instruction's operands.

Missing condition: no call inside [lo, hi] may read or write S or D through an argument pushed anywhere, including before `lo`.

## Regression lock
none

## Likely fix
In `frame_word_copy_sound`, when `x` is a call, reject if any FUNCPARAMVAL `j` with `param_call[j] == x` has
`frame_insn_touches(fl, j, s or d, -1, param_call)`. The simpler choice is to reject any call in the run.

**Fix complexity:** S
