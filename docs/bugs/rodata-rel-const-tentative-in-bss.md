# `__rodata_relative` pointer to a const tentative (zero-initialised) object fails at link

**Status:** open · **Severity:** rejects valid code (link error; judge verdict `error`) · **Found:** 2026-12-10 (review of value/rodata_rel.c; filed under the rejects-valid policy of 2026-12-10) · **Reported by:** Sonnet 5.5 (Claude Code), verified by Claude Opus 5.5

## Reproducer

```c
#include <stdio.h>
const int tent[3];
static const int *__rodata_relative p = tent;
__attribute__((noinline)) int f(const int *__rodata_relative *a) { return (*a)[1]; }
int main(void) { printf("%d\n", f(&p)); return 0; }
```

Hosts (`__rodata_relative` defined away): `0`. tcc, every level: no binary,
`tcc: error: 'tent' is not in .rodata: a __rodata_relative pointer (or a share-rodata reference) cannot reach it`.
`static const int tent[3];` fails the same way. With `const int tent[3] = {0,5,0};` it builds and runs.

## Where

source/frontend/gen/value/rodata_rel.c: `rodata_rel_init`, lines 126-136. The comment at 126-127 says a
tentative object "ends in .rodata only if it is const", and 129-135 accept it when const; but a const
tentative (SHN_COMMON) object is allocated in .bss, so the linker refuses the relocation afterwards.

Missing condition: a const tentative target is accepted although it is allocated in .bss, not .rodata.

## Likely fix

Allocate a const tentative object that a `__rodata_relative` reference reaches in .rodata (zero-filled) — C
makes it zero and unmodifiable, so .rodata is a valid home — or reject in `rodata_rel_init` with a front-end
message naming the cause (worse: the program is valid).

**Fix complexity:** M
