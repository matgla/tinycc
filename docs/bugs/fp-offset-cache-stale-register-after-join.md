# -ffp-offset-cache reuses a callee-saved register that no longer holds the frame address

**Status:** closed (fixed 2026-12-23: disabled the stale `tcc_ir_opt_fp_cache_lookup` in `tcc_machine_addr_of_stack_slot` since the cache is never invalidated on register writes, at labels/joins, or inside IT blocks) · **Severity:** correctness (miscompile, only with -ffp-offset-cache, which is off by default) · **Found:** 2026-12-10 (Sonnet review of `tcc_ir_opt_fp_cache_lookup` / `tcc_ir_opt_fp_cache_invalidate_reg`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`tcc_machine_addr_of_stack_slot` (arm-thumb-emit.c) records `frame_offset -> dest_reg` (r4-r11) in the
FP materialisation cache and later answers a request for the same slot address with that register
(a `mov`, or nothing when the register is the same). Nothing ever tells the cache that the register was
overwritten or that control joined from a path where it holds something else:
`tcc_ir_opt_fp_cache_invalidate_reg` (and `tcc_opt_fp_mat_cache_invalidate_reg`) has no caller, and
`tcc_ir_opt_fp_cache_clear` runs only before each codegen pass (codegen.c:4791, 7358, 7705), not at
labels / branch joins or when the allocator reuses the register.

## Reproducer
```c
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "-ffp-offset-cache")
#endif
__attribute__((noinline)) unsigned sink(unsigned *p, unsigned v) { p[0] += v; return p[0] ^ v; }
__attribute__((noinline)) unsigned id(unsigned v) { return v * 3 + 1; }
__attribute__((noinline)) unsigned f(unsigned x, unsigned y)
{
  unsigned a[4] = {1, 2, 3, 4};
  unsigned b[4] = {5, 6, 7, 8};
  unsigned s = 0;
  unsigned *p = (x & 1) ? a : b;
  unsigned t = id(s + x);
  s += sink(p, t);
  unsigned *q = (y & 2) ? b : a;
  unsigned w = id(t);
  s += sink(q, w) + t;
  unsigned *r = (w & 1) ? a : b;
  s += sink(r, t) + sink(a, w) + sink(b, t);
  return s + a[0] + b[0];
}
int main(void)
{
  printf("%u\n", f(3, 4));
  printf("%u\n", f(10, 21));
  return 0;
}
```

| build | output |
|---|---|
| hosts (clang ASan/UBSan, clang -O2, gcc -O2) | `305` / `822` |
| tcc -O0 | `305` / `822` |
| tcc -O1 | `305` / `1011` |
| tcc -O2 | `305` / `1011` |
| tcc -Os | `305` / `1011` |
| tcc -O1 / -O2 without the pragma | `305` / `822` |

A loop form of the same shape (pack `out/d.c`) HardFaults at -O1/-O2/-Os (BFAR 0x8980213A); without the
option (`out/d_noopt.c`) it agrees with the hosts.

## Root cause
Pass: none (backend emitter, option-gated: `-ffp-offset-cache`).
`source/backend/arch/arm/thumb/arm-thumb-emit.c: tcc_machine_addr_of_stack_slot`: the lookup at line 2348
trusts the entry; records at lines 2374 and 2400. `source/opt/engine/fp_mat_cache.c:98`
(`tcc_opt_fp_mat_cache_lookup`) only checks `entries[i].valid`.

Disassembly of `f` at -O1 (a at sp+16, b at sp):
```
3c: ands.w r1, r0, #1
40: bne.n  46
42: mov    r4, sp          ; p = b
44: b.n    48
46: add    r4, sp, #16     ; p = a   <- recorded: offset of a -> r4
...
58: ands.w r0, r8, #2
5c: beq.n  60              ; q = a: "add r4, sp, #16" is omitted (cache hit, same register)
5e: mov    r4, sp          ; q = b
60: ...                    ; q = r4, still b when x is even and y&2 == 0
```
With `f(10, 21)` p = b, then q must be a, but r4 still holds b's address: the second `sink` adds to b.
The entry recorded on one arm of the first ternary is used after the join, where r4 may hold the
other address. (The libtcc.c:5341 comment already notes the option "miscompiles loops"; no report
existed.)

Missing condition: a cache entry may be used only if its register has not been written, and control
has not joined from another path, since the entry was recorded.

## Regression lock
none

## Likely fix
Clear the cache at every label / jump target and call `tcc_ir_opt_fp_cache_invalidate_reg` from the
emitter's register-write choke point (or after each IR instruction whose destination is a callee-saved
register); or drop the cache.

**Fix complexity:** M

## Second way


**Status:** open · **Severity:** correctness (miscompile, only with -ffp-offset-cache: off by default, libtcc.c:5341-5343 notes it "miscompiles loops") · **Found:** 2026-12-10 (Sonnet review of `tcc_opt_fp_mat_cache_lookup`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`tcc_opt_fp_mat_cache_lookup` answers "register rN holds fp+offset" for any entry recorded earlier in the same
codegen pass. Nothing removes an entry when rN is written: `tcc_ir_opt_fp_cache_invalidate_reg`
(fp_cache_shim.c:48) has no caller, and `tcc_ir_opt_fp_cache_clear` runs only when a codegen pass starts
(codegen.c:4791, 7358, 7705), not at labels or jump targets. The emitter then trusts a stale register; on a hit with
the cached register equal to the destination it emits nothing at all, which inside an IT block shifts the block onto
the following instructions.

## Reproducer
`out/p1.c`, judged `hit`:
```c
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "-ffp-offset-cache")
#endif
__attribute__((noinline)) int f(int n, int sel)
{
  int a[40], b[40];
  int s = 0;
  for (int i = 0; i < 40; i++) { a[i] = i * n; b[i] = i + n; }
  for (int i = 0; i < n; i++) {
    int *p;
    if (sel & (1 << (i & 3))) p = a; else p = b;
    s += p[i] * 3 + a[i + 1] + b[i + 2];
    if (i & 1) s ^= b[i];
  }
  return s;
}
int main(void)
{
  printf("%d\n", f(30, 5));
  printf("%d\n", f(17, 10));
  return 0;
}
```

| build | output |
|---|---|
| hosts | `36443` `6967` |
| tcc -O0, -O2, -Os | `36443` `6967` |
| tcc -O1 | `1944692899` `771210656` |
| tcc -O1 without the pragma | `36443` `6967` |

Disassembly of `f` at -O1 (`armv8m-tcc -c`, with the option; without it the code is the same except as noted):
```
add   r4, sp, #160          @ a's address: recorded as "r4 = sp+160"
...
mov   r4, sp                @ r4 overwritten; and r4 = i&3, r5&1 below: entry kept
...
ite   ne
movne r4, sp                @ without the option: addne r4, sp, #160 / moveq r4, sp / ldr.w ...
ldreq.w r5, [r4, r3, lsl #2]   @ the hit emitted nothing: the load became conditional
add.w r4, r3, #1
mov   r6, r4                @ "sp+160" taken from r4, which holds i+1 (without the option: add r6, sp, #160)
ldr.w ip, [r6, r4, lsl #2]
```
Why -O2 and -Os print the right values was not studied (their code differs).

## Root cause
Pass: none (Thumb codegen, option -ffp-offset-cache).
- source/backend/arch/arm/thumb/arm-thumb-emit.c:2348-2358: a hit with a callee-saved register returns after an
  optional `mov` (none when `cached_reg == dest_reg`), with no check that the register still holds the address and
  none for an open IT block.
- arm-thumb-emit.c:2374, 2400 record entries; source/opt/engine/fp_mat_cache.c:98-122 (`tcc_opt_fp_mat_cache_lookup`)
  returns any valid entry; `tcc_opt_fp_mat_cache_invalidate_reg` (reached only through the uncalled shim) is the
  only remover besides the per-pass clear.

Missing condition: an entry is valid only while its register is unmodified and on every path to the use (cleared at
labels/branch targets, invalidated on every write of rN); and a hit must still emit an instruction inside an IT block.

## Regression lock
none

## Likely fix
Invalidate the entry on every register write in the Thumb emitter (as the mov-equivalence and immediate caches do)
and clear the cache at every label, and never elide the instruction inside an IT block; or delete the cache, which is
off by default.

**Fix complexity:** M
