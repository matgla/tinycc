# A struct aligned to 65536 or more gets alignment 0 (stored in the 16-bit Sym.r), so it overlaps the member before it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `struct_layout`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`struct_layout` stores the record alignment in `type->ref->r` (source/frontend/gen/decl/struct.c:370), an
`unsigned short` (source/include/tcc.h:824/861). `__attribute__((aligned(65536)))` becomes 0: `_Alignof` gives 0,
and when the struct is a member of another struct, `c = (c + align - 1) & -align` (struct.c:265) with align 0 puts
it at offset 0, on top of the members before it. The enclosing struct's size and every later offset are wrong.

## Reproducer
```c
#include <stdio.h>
#include <stddef.h>
struct S { char c; } __attribute__((aligned(65536)));
struct T { char x; struct S s; char y; };
int main(void){
  printf("%u %u\n",(unsigned)sizeof(struct S),(unsigned)_Alignof(struct S));
  printf("%u %u %u\n",(unsigned)sizeof(struct T),(unsigned)offsetof(struct T,s),(unsigned)offsetof(struct T,y));
  return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan), clang -O2, gcc -O2 | `65536 65536` / `196608 65536 131072` |
| tcc -O0, -O1, -O2, -Os | `65536 0` / `65537 0 65536` |

The judge's verdict is `o0`; the other levels were run on QEMU (`tcc_run`). arm-none-eabi-gcc (cortex-m33) also
gives offsetof(T, s) == 65536 (static assert).

## Root cause
Pass: none (front end, record layout).
- source/frontend/gen/decl/struct.c:366-370: `a` (1 << 16) is stored into `type->ref->r`, an `unsigned short`.
- Missing condition: the alignment must fit the field that stores it (or be rejected with a diagnostic).
`type_size` then reads the truncated 0 back as the alignment.

## Regression lock
none

## Likely fix
Store the alignment as its log2 (fits easily), or reject alignments above 32768 with an error as GCC-compatible
compilers that cap alignment do. Check the other readers of `ref->r` for structs.

**Fix complexity:** S
