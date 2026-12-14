# The .rodata template of a large local array misses range-designator copies and override clearing

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `decl_initializer`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
For a local array over 256 bytes, `decl_init_template` parses the initializer once with `const_probe` set and, if
the probe did not fail, copies a .rodata template instead of storing each element. Only `init_putv` writes the
probe buffer. The copies made for a range designator (`[a ... b] = v`, made with `vstore` under nocode_wanted) and the
clearing of an overridden subobject (`init_putz`) never reach it, and neither marks the probe failed. The template
then holds only the first element of a range, and the old values of an overridden subobject.

## Reproducer
`out/b.c` (range):

```c
#include <stdio.h>
#define X4 0x01010101,0x01010101,0x01010101,0x01010101
__attribute__((noinline)) int f(void)
{
  int a[80] = {[0 ... 39] = 7, X4, X4, X4, X4, X4, X4};
  int s = 0;
  for (int i = 0; i < 40; i++) s += a[i];
  return s;
}
int main(void) { printf("%d\n", f()); return 0; }
```

`out/c.c` (override):

```c
#include <stdio.h>
__attribute__((noinline)) int f(int i)
{
  struct S { int v[4]; } a[20] = { [0] = {{1,2,3,4}}, [0] = {{9}},
    [1] = {{0x01010101,0x01010101,0x01010101,0x01010101}},
    [2] = {{0x01010101,0x01010101,0x01010101,0x01010101}},
    [3] = {{0x01010101,0x01010101,0x01010101,0x01010101}},
    [4] = {{0x01010101,0x01010101,0x01010101,0x01010101}},
    [5] = {{0x01010101,0x01010101,0x01010101,0x01010101}},
    [6] = {{0x01010101,0x01010101,0x01010101,0x01010101}} };
  return a[0].v[i];
}
int main(void) { printf("%d ", f(0)); printf("%d ", f(1)); printf("%d\n", f(3)); return 0; }
```

| | b.c | c.c |
|---|---|---|
| clang (ASan, UBSan), clang -O2, gcc -O2 | `280` | `9 0 0` |
| tcc -O0, -O1, -O2, -Os | `7` | `9 2 4` |

Judge verdict `o0` for both; -O1/-O2/-Os run with `tcc_run`. The same overrides and range in a 16-byte local
(`out/g.c`, not templated) are right.

## Root cause
Pass: none (front end).
- source/frontend/gen/init/initializer.c:982-990 (`decl_designator`, `nb_elems > 1`, local branch): the range copies
  are `vstore`s, which emit nothing under the probe's nocode_wanted and do not touch `p->const_probe_data`.
- source/frontend/gen/init/initializer.c:350 (`init_putz`), called for the overridden subobject (alloc.c:240 after
  `decl_designator` drops DIF_CLEAR at initializer.c:933-937): no `p->const_probe` case.
- source/frontend/gen/init/alloc.c:516-561 (`decl_init_template`) trusts the buffer when `const_probe_failed` is 0.
  `init_putv` (initializer.c:1056) is the only writer of the buffer.

Missing condition: every write or clear the per-element pass makes must be applied to the probe buffer, or set
`const_probe_failed`.

## Regression lock
none

## Likely fix
Under `p->const_probe`: in `init_putz` memset the range of `const_probe_data` (and emit nothing); in the range branch
of `decl_designator` memcpy the first element within the buffer. Or simply set `const_probe_failed` in both places.

**Fix complexity:** S
