# A block-scope compound literal of a type aligned past 8 bytes is not aligned to it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-24 (while fixing overaligned-local-slot-not-aligned) · **Reported by:** claude-sonnet-5-6

## Summary
Named automatic objects aligned past what a frame slot gives (8 bytes on Arm) are now placed at run time in a longer
buffer (`overaligned_local_declare`, source/frontend/gen/init/alloc.c). A compound literal has no name (`v == 0`) and
keeps an ordinary slot.

## Reproducer
```c
#include <stdint.h>
#include <stdio.h>
struct __attribute__((aligned(32))) L { int a; };
__attribute__((noinline)) unsigned al(const void *p) { return (unsigned)((uintptr_t)p & 31u); }
int main(void) { int k; printf("%u\n", al(&(struct L){1})); return 0; }
```
gcc prints 0 (found by reading; the frame slot cannot be 32-byte aligned).

## Root cause
Pass: none (frame layout). `decl_initializer_alloc` redirects only `v != 0`.
