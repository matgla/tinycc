# copy_source_load_fwd: csf_and_of_same_location takes a sign-extended narrow read for the word's own bits, so a full-word store is said to leave the upper bits unchanged

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `csf_store_changed_mask`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`csf_store_changed_mask` recognises a store of `(G & keep) | rest` as a read-modify-write and says only
`~keep | ones(rest)` can change. `csf_and_of_same_location` accepts any read of `(sym, addend)` without comparing
its width or signedness with the store's. A signed 8-bit read of `G.c` is sign-extended to 32 bits, so
`G.c & -256` is 0 or 0xFFFFFF00 whatever the upper bytes of the word were: the 32-bit store of it rewrites bits
8..31, but the mask calls them kept. A local copy's read that demands only those bits is then forwarded to the
global, past the store, and reads the new value.

## Reproducer
```c
#include <stdio.h>
union U { int w; signed char c; };
union U G;
int sink;
__attribute__((noinline)) void bump(void) { sink++; }
__attribute__((noinline)) int f(int r, int p)
{
  int b = G.w;
  bump();
  union U x = G;
  G.w = (G.c & -256) | (r & 0xFF);
  int res = (x.w & -256) == p;
  return res * 100 + (b >> 31) + (G.w >> 30);
}
int main(void)
{
  G.w = 0x80;
  printf("%d\n", f(5, 0));
  return 0;
}
```
(`b = G.w` and `G.w >> 30` are there so `csf_global_field_read_exists` passes; `== p` so `csf_reaches_compare`
passes.)

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `99` |
| tcc -O0 | `99` |
| tcc -O1, -O2, -Os | `-1` |
| tcc -O1, -O2, -Os with TCC_DISABLE_PASS=copy_source_load_fwd | `99` |

Judge verdict `hit` (irexec culprit `ZZ_csfwd`); the levels and the disabling runs on QEMU (`tcc_run`).

IR of `f` at -O1 before and after the pass (`ZZ_csfwd`); only instruction 10 changes:
```
0003: T0 <-- GlobalSym(G)***DEREF*** [LOAD]
0004: StackLoc[-8] <-- T0 [STORE]                the copy x
0005: T1 <-- GlobalSym(G)***DEREF*** [LOAD]      G.c, 8-bit signed read
0006: T2 <-- T1 AND #-256
0007: T3 <-- P0 AND #255
0008: T4 <-- T2 OR T3
0009: GlobalSym(G)***DEREF*** <-- T4 [STORE]     32-bit store: bits 8..31 become 1s
0010: T6 <-- StackLoc[-8] AND #-256              before
0010: T6 <-- GlobalSym(G)***DEREF*** AND #-256   after: reads 0xFFFFFF00, not 0
```

## Root cause
Pass: copy_source_load_fwd (`ZZ_csfwd`).
source/opt/flat/memory/copy_source_load_fwd.c, `csf_and_of_same_location` lines 169-182: the AND's input is
matched to the stored location by sym and addend only (inline read at 169-170, LOAD temp at 172-180); the read's
btype is never compared with the store's, and line 194 hands back the AND immediate as the mask of preserved bits.
`csf_store_changed_mask` (line 223) then returns `~keep | csf_ones_mask(...)`, which misses bits 8..31 the sign
extension rewrote; the caller (line 415) lets the copy's read through the store. That the signed narrow read is the
cause is an inference from the IR and the disabling run (the dump does not print btypes).

Missing condition: the read under the AND must have the store's width (or be zero-extended with `keep` inside its
width) for the AND's result bits to be the word's own bits.

## Regression lock
none

## Likely fix
In `csf_and_of_same_location`, require `ir_opt_store_btype_size_bytes` of the read (the inline `mem` operand, or
the LOAD's src1) to equal the store's width; or clamp `keep &= width_mask(read)` for a zero-extended read and
treat every higher bit as changed.

**Fix complexity:** S
