# Codegen at -O0 leaves out a reload at a label that only `goto *p` reaches

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of `try_relayout_loop`) · **Reported by:** claude-sonnet-5-5 (program), claude-opus-5-5 (cause)

## Summary
`s += 10; latch: ; s++;`. The reload of `s` after the label is left out, because the store before it has the value in `r0`. `goto *p` to the
label comes with another `r0`.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) int k(int n, int m) {
  int s = 0, i = 0;
  void *t = m ? &&latch : &&top;
  goto *t;
top:
  for (i = 0; i < n; i++) {
    s += 10;
    latch: ;
    s++;
  }
  return s;
}
int main(void) { printf("%d\n", k(3, 0)); printf("%d\n", k(3, 1)); return 0; }
```
Host: `33`, `23`. tcc -O0: `33`, `268435994` (an address; the value varies). The other levels were not judged, since the judge stops at an -O0 difference.

```
a0: str r0, [sp, #44]      s += 10
a2: str r0, [sp, #24]      latch is here; `ldr r0, [sp, #44]` is missing
```

## Root cause
`source/ir/codegen.c`, the instruction loop: 5058 resets `spill_cache.last_emit_kind` at `cq->is_jump_target`. The label's position has no jump of the IR,
so this does not see it. Two caches can drop the reload (`spill_cache.last_emit_*` and the STR/LDR cache); which of them did was not traced.

Missing condition: **a label whose address is taken resets the caches like a jump target**.

## Regression lock
None.

## Likely fix
Not tried. Mark the positions of address-taken labels as jump targets before codegen.

**Fix complexity:** S
