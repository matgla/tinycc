# A 64-bit literal load shares a 4-byte pool entry of the same value and reads the next word as its high half

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (function review of th_literal_pool_generate) · **Reported by:** Sonnet 5.5 (Claude Code)

## Summary
The literal pool de-duplicates entries by `(sym, imm)` only. A 32-bit `LDR` of 0x12345678 and a 64-bit `LDRD` of
0x12345678ull have the same key. If the 32-bit one is pooled first, the `LDRD` is pointed at its single word and takes
whatever follows (another literal, an address, or code) as the high half.

## Reproducer
Program: `out/ldrd_share_inl.c` (judge: hit at -O1, -O2, -Os).

```c
#include <stdio.h>
volatile unsigned g32;
static inline unsigned key(void) { return 0x12345678u; }
__attribute__((noinline)) unsigned long long f(int c)
{
  g32 = key();
  return c ? 0x12345678ull : 0x1122334455667788ull;
}
int main(void)
{
  unsigned long long a = f(1);
  printf("%016llx\n", a);
  unsigned long long b = f(0);
  printf("%016llx\n", b);
  printf("%08x\n", g32);
  return 0;
}
```
Expected (hosts, tcc -O0): `0000000012345678 / 1122334455667788 / 12345678`.
-O1, -O2, -Os: `8000032012345678 / 1122334455667788 / 12345678`.

`out/ldrd_share.c` writes `g32 = 0x12345678u;` directly in `f`; there -O0 is wrong too (judge: o0). -O0 is right above only because
`key` is not inlined there, so the 32-bit literal lands in another function's pool.

-O1 code:
```
ldr  r1, [pc, #16]        @ 14
...
ldrd r0, r1, [pc, #4]     @ 14   <- reads 14 and 18
14: .word 0x12345678
18: .word 0x00000000      <- address literal of g32 (relocated)
```

## Root cause
`source/backend/arch/arm/thumb/arm-thumb-emit.c`: `th_literal_pool_find_or_allocate` (with `literal_pool_hash_find`
and `literal_pool_lookup_cache_find` in `arm-thumb-gen.c`) matches on symbol and value, never on `data_size`.
`th_literal_pool_generate` (`arm-thumb-gen.c:3758`) then gives the shared entry the original's position.

Missing condition: an entry may share another's literal only if the original is at least as wide as the load that
shares it.

## Regression lock
None.

## Likely fix
Make the width part of the key, or reject a match with `pool[found].data_size < data_size` (the caller has to pass the
width into `th_literal_pool_find_or_allocate`, since `entry->data_size` is set after it returns). The lookup cache must
then also point at the new 8-byte entry.

**Fix complexity:** S
