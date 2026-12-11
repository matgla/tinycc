# -fstack-usage counts SP-relative STR.W/LDR.W [SP,#imm12] as a write-back push/pop

**Status:** open · **Severity:** correctness (wrong -fstack-usage / -Wstack-usage result, false warning) · **Found:** 2026-12-09 (review of arm-thumb-emit.c) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`th_su_sp_delta` takes a 32-bit `STR/LDR{,B,H}.W Rt,[SP,#imm12]` (T3 encoding) for the write-back form
(T4, `[SP,#-imm]!`) whenever `imm12 & 0x900 == 0x900`, i.e. for SP offsets 0x900-0x9FF, 0xB00-0xBFF,
0xD00-0xDFF and 0xF00-0xFFF. It adds or subtracts the low byte of the offset to the tracked SP depth.
The reported stack use of a function with a frame over 2304 bytes is then wrong, and
`-Wstack-usage=N` / `-Wframe-larger-than=N` warn when the real use is below N.

## Reproducer
`out/su_ldr_imm12_depth.c` (judge verdict `o0`):
```c
// diag: -Wstack-usage=3400
__attribute__((noinline)) int f(volatile int *p, int a, int b) { return p[a] + b; }
__attribute__((noinline)) int g(int i, int j)
{
  volatile int big[800] = {0};
  int s = 0;
  big[0] = i;
  big[600] = j;                 /* str.w r0,[sp,#2424] and ldr.w r0,[sp,#2424]: imm12 = 0x978 */
  for (int k = 0; k < 4; k++)
    s += big[600] + big[0] + f(big, k, s);
  return s;
}
```
| build | `-Wstack-usage=3400` | `-fstack-usage` for `g` |
|---|---|---|
| hosts (expected) | no warning | - |
| tcc -O0 | `stack usage of 'g' is 3480 bytes, larger than 3400 bytes` | `3480 dynamic,bounded` |
| tcc -O1 / -O2 / -Os | `... is 3408 bytes ...` | (-O1) `3408 dynamic,bounded` |

Real use at -O0 is 3240 (`push {r4,r5,lr}` = 12 plus `subw sp,sp,#3228`); the `str.w`/`ldr.w r0,[sp,#2424]`
(h2 = 0x0978, bit 9 clear) each add 0x78 = 120: 3240 + 240 = 3480. At -O1 real use is 3216 (16 + 3200) and
`str.w r5,[sp,#2400]` / `ldr.w r0,[sp,#2400]` add 2 x 0x60: 3408. With `big[300]` instead (offset 1200, 0x4B0,
bit 8 clear) the same function reports `3240 static` (-O0) and `3216 static` (-O1), which is right.

## Root cause
source/backend/arch/arm/thumb/arm-thumb-emit.c `th_su_sp_delta`, line 112:
`(h1 & 0xFE0F) == 0xF80D && (h2 & 0x0900) == 0x0900`. The mask leaves bit 7 of `h1` free. Bit 7 is 0 in
the T4 (imm8, P/U/W) form and 1 in the T3 (imm12) form, where bits 11 and 8 of `h2` are just bits of the
offset. Missing condition: the write-back form is only taken when `(h1 & 0x0080) == 0`.

## Regression lock
none

## Likely fix
Use `(h1 & 0xFE8F) == 0xF80D` on line 112. The `dynamic,bounded` qualifier is not a second bug: it is
`f.transient > 0` (stack_usage.c:404, qualifier 1), and the transient depth here is exactly the false
+240 / +192 from the matched loads and stores; after the fix it should go back to `static`.

**Fix complexity:** S
