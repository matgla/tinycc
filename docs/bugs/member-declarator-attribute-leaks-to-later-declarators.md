# `aligned` / `packed` after one member declarator also applies to the later declarators of that declaration

**Status:** open · **Severity:** correctness (wrong struct layout / ABI) · **Found:** 2026-12-08 (Sonnet review of `struct_member`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
In `struct S { int a __attribute__((aligned(16))), b; };` tcc aligns `b` to 16 as well; with `packed` it packs `b`.
GCC and Clang apply a post-declarator attribute to its own declarator only.

## Reproducer
```c
#include <stdio.h>
#include <stddef.h>
struct S { char c; int a __attribute__((aligned(16))), b; char d; };
int main(void){
  printf("%d\n", (int)offsetof(struct S,a));
  printf("%d\n", (int)offsetof(struct S,b));
  printf("%d\n", (int)offsetof(struct S,d));
  printf("%d\n", (int)sizeof(struct S));
  return 0;
}
```

| program | gcc, clang | tcc -O0 |
|---|---|---|
| out/leak_aligned.c (above) | `16 20 24 32` | `16 32 36 48` |
| out/leak_packed.c (`int a __attribute__((packed)), b;` after a `char`; offsets a, b, size) | `1 8 12` | `1 5 9` |
| out/leak_bf.c (`int a:3 __attribute__((aligned(8))), b:3; char d;`; size, offset of d) | `16 9` | `24 17` |

The judge compared -O0; the layout is decided in the front end, before any pass.

## Root cause
Pass: none (front end). source/frontend/gen/decl/struct.c, `struct_member`, loop at line 997: one `AttributeDef *ad1`
serves every declarator. Lines 999-1001 restore only `attr_deprecated`, its message and `attr_yasc_ptr`; `ad1->a`
(copied to the member at line 1105) keeps what `type_decl` (1014) or `parse_attribute` (1056) added for earlier ones.
Missing condition: each declarator must start from the attributes of the specifiers only.

## Regression lock
none

## Likely fix
Save the whole `*ad1` after `btype_no_auto` and restore it at the top of each iteration (this replaces the three
single-field restores). Specifier attributes (`__attribute__((packed)) int a, b;`) stay shared.

**Fix complexity:** S
