# An inline asm output to a `char`, `short` or bit-field lvalue is stored as a whole 32-bit word

**Status:** open · **Severity:** correctness (miscompile, neighbours overwritten) · **Found:** 2026-12-07 (Sonnet review of `asm_instr`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
After the asm body, the output operand's register is written back to its C lvalue. For an output through a pointer to
`unsigned char` or `short`, tcc emits `str` (4 bytes) instead of `strb`/`strh`, so the three or two bytes after the
object are overwritten. A bit-field output is stored the same way, over the whole containing word, wiping the other
fields.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) void f(unsigned char *c, short *s, int v)
{
  asm("" : "=r"(*c) : "0"(v));
  asm("" : "=r"(*s) : "0"(v));
}
int main(void)
{
  unsigned char c[4] = {9, 9, 9, 9};
  short s[2] = {9, 9};
  f(c, s, 1);
  printf("%d %d\n", c[0], c[1]);
  printf("%d %d\n", s[0], s[1]);
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `1 9` / `1 9` |
| tcc -O0, -O1, -O2 | `1 0` / `1 0` |

-O0 code of `f`: `mov r0, r5; str r0, [r6]` and `mov r0, r5; str r0, [r4]` (word stores for both outputs).

Judge verdict `o0` (out/nar.c). Bit-field forms: out/s1.c function `bf` (`asm("" : "=r"(s->a) : "0"(v))` on a 5-bit
field next to a 20-bit field set to 77): hosts `40977`, tcc -O0 and -O1 `40000`. out/mc2.c (`mrs` into a bit-field and
into `*c` of an `unsigned char` array, host side emulated): hosts `10771` `9`, tcc -O0 `10001` `0`; -O1 happens to be
right there.

## Root cause
Pass: none (inline asm output store, every level).
- source/frontend/tccasm.c:2228-2230 records each output as one ASM_OUTPUT with the operand's SValue.
- source/backend/arch/arm/thumb/arm-thumb-asm.c:612-677 (`asm_gen_code` epilog, the plain store at 673-674) stores `op->reg` back through
  `tcc_gen_mach_store_from_reg` with the operand rebuilt by `asm_operand_irop`; it has no bit-field
  (read-modify-write) path, and for the char/short pointer outputs the emitted store is a word `str`.
Missing condition: the output store must use the lvalue's own width, and a bit-field output must be inserted into its
field. Which step loses the 8/16-bit width (the SValue saved for the operand or its IR rebuild) is inferred, not traced.

## Regression lock
none

## Likely fix
Have the front end store outputs itself: give the asm a temporary of the operand's type and emit an ordinary C store
(`vstore`, which handles widths and bit-fields) after INLINE_ASM, as GCC's "=r" semantics allow; or carry the btype
and bit-field info into the epilog store.

**Fix complexity:** M

## Second way: an in-out `"+r"` operand bound to a struct's `char`/`short` member is written back as a word, filling the neighbour with the sign-extended operand

program from the local review pipeline (qwen3.8-flash-next + qwen4-35b-a3b), 2026-12-09

```c
// target: asm_gen_code - condition 9 - an output bound to a narrow lvalue must not store over its neighbour
#include <stdio.h>

struct pair8 { signed char a; signed char b; };
struct pair16 { short a; short b; };

__attribute__((noinline))
static int narrow_char_store(signed char v)
{
    struct pair8 p;
    p.a = v;
    p.b = 0x7f;

    __asm__ volatile("" : "+r"(p.a) : : );

    return (unsigned char)p.a + 256u * (unsigned char)p.b;
}

__attribute__((noinline))
static int narrow_short_store(short v)
{
    struct pair16 p;
    p.a = v;
    p.b = (short)0x1234;

    __asm__ volatile("" : "+r"(p.a) : : );

    return (unsigned short)p.a + 65536u * (unsigned short)p.b;
}

int main(void)
{
    printf("%d %d\n", narrow_char_store(0x02), narrow_char_store(0x80));
    printf("%d %d\n", narrow_short_store(0x0102), narrow_short_store(0x7f7f));
    return 0;
}
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `32514 32640` / `305398018 305430399` |
| tcc -O0 (judge verdict `o0`; -O1/-O2/-Os not compared) | `2 65408` / `258 32639` |

No pass is isolated: `arm-thumb-asm`, `ra`, `ssa`, `flat` disabled individually and all gated passes disabled together still print `2 65408` / `258 32639` at -O0, and irexec blames no pass (`irexec: None`); `-dump-ir-passes=all` shows the suspect pass "changed nothing visible, or it has no dump", and there is no "IR after the pass" dump.

Front-end IR (`-dump-ir`, before optimizations, `narrow_char_store`) shows the neighbour field being initialized at the right byte offset and the asm operand emitted against the struct base with no width in the dump:

```
0002: T0***DEREF*** <-- T1 [STORE]          ; p.a = v
0004: T3 <-- T2 ADD #1
0005: T3***DEREF*** <-- #127 [STORE]        ; p.b = 0x7f, byte offset 1
0006: T4 <-- Addr[StackLoc[-2]]
0007: VReg? <-- T4***DEREF***               ; asm operand read
0008: VReg? <-- #0
0009: T4***DEREF*** <--                     ; asm write-back, no width visible
0011: T6 <-- T5***DEREF*** [LOAD]           ; the read-back
```

The `struct pair16` function is the same shape with `T2 ADD #2` / `#4660` for the neighbour and `T9 ADD #2` for the read-back. The dump carries no btype, so the 8/16-bit width is lost exactly where the report infers ("Which step loses the 8/16-bit width (the SValue saved for the operand or its IR rebuild) is inferred, not traced"). The wrong values are consistent with a 4-byte store of the operand value: 2 → neighbour byte `0x00`, -128 (0xFFFFFF80) → neighbour byte `0xFF`, 258 and 32639 → neighbour halfword `0x0000`.

Missing condition here: the same one the report states — "the output store must use the lvalue's own width" — reached through a `"+r"` in-out operand bound to an aggregate member rather than a `"=r"` output through a pointer, with no bit-field involved.
