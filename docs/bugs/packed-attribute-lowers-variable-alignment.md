# `__attribute__((packed))` on a variable lowers its alignment to 1; an aligned 64-bit access then faults

**Status:** open · **Severity:** correctness (misaligned object, LDRD UsageFault, every level) · **Found:** 2026-12-07 (Sonnet review of `decl_initializer_alloc`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`decl_initializer_alloc` sets `align = 1` when the declaration carries `packed` without `aligned`
(init/alloc.c:776-779). GCC and clang ignore `packed` on a variable (it applies to struct members and types), so a
`long long v __attribute__((packed))` keeps 8-byte alignment there. tcc places the global right after a `char`, at an
odd address; a `long long *` to it is then dereferenced with `LDRD`, which faults on an unaligned address.

## Reproducer
```c
#include <stdio.h>
#include <stdint.h>
char pad = 1;
long long v __attribute__((packed)) = 5;
__attribute__((noinline)) int mis(void *p){ return (int)((uintptr_t)p & 7); }
__attribute__((noinline)) long long rd(long long *p){ return p[0] + 1; }
int main(void){ char c = 1; long long w __attribute__((packed)) = c;
  printf("%d\n", mis(&v)); printf("%d\n", mis(&w)); printf("%lld\n", rd(&v) + rd(&w)); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `0` `0` `8`, exit 0 |
| tcc -O0, -O1 | `1` `0`, exit 1, `HardFault ... CFSR=0x01000000` (UNALIGNED UsageFault) |

Judge verdict `o0` (out/i.c; the pack's copy also declares an unused packed struct). The local `w` happens to land
aligned; the global `v` does not.

## Root cause
Pass: none (front end).
- init/alloc.c:776-779: `else if (ad->a.packed) align = 1;` applies to every declaration, variables included.
Missing condition: `packed` must not lower the alignment of a variable (only of struct members / types); the variable
keeps `type_size`'s alignment unless `aligned` says otherwise.

## Regression lock
none

## Likely fix
Drop the `packed` branch for object declarations (or ignore `packed` on a non-member declaration with a warning, as GCC
does).

**Fix complexity:** S
