# `enum E {...} __attribute__((mode(QI)))` does not change the enum type: `sizeof(enum E)` stays 4

**Status:** open · **Severity:** correctness (layout / ABI) · **Found:** 2026-12-15 (Sonnet review of `parse_attribute`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GCC applies a `mode` attribute written after an enum's `}` to the enum type itself: `enum E` becomes 1 byte
everywhere it is used. tcc's `struct_decl` parses no trailing attribute list for an enum (only the struct/union branch
calls `parse_attribute(&d->ad)`), so the list is read by `parse_btype_body` into the declaration's `AttributeDef`,
which retypes only the object declared in that declaration. The enum type stays 4 bytes.

## Reproducer
`out/q2.c` (the padding lines before the enum only make the judge count the parser's lines; `out/mode_enum.c` is the
same without them):
```c
#include <stdio.h>
enum E { A, B } __attribute__((__mode__(__QI__)));
struct S { enum E a, b; };
int main(void) { printf("%d %d\n", (int)sizeof(enum E), (int)sizeof(struct S)); return 0; }
```
| | output |
|---|---|
| gcc, clang | `1 2` |
| tcc -O0 (judge `o0`) | `4 8` |

With an object in the same declaration, `enum E { A, B } __attribute__((__mode__(__QI__))) x;` printing
`sizeof(enum E), sizeof x`: gcc -m32 `1 1`, tcc -O0 `4 1` (the object is retyped, the enum is not).
Front end, so every -O level.

## Root cause
Pass: none (front end).
- source/frontend/gen/decl/struct.c:1453 (`struct_decl`): the enum branch calls `struct_decl_enum_body` and parses no
  attribute list after `}`; `parse_attribute(&d->ad)` at line 1490 is in the struct/union branch only.
- source/frontend/gen/decl/btype.c:522-528 (`parse_btype_body`): the list is read into the declaration's `ad` and
  `attr_mode` rewrites only the declaration's basic type `t`, not the enum's `Sym`.

Missing condition: an `attr_mode` in the attribute list right after an enum body sets the enum type's size and
alignment (as GCC does), not only the type of the declarator that follows.

## Regression lock
none

## Likely fix
In `struct_decl`, parse the attribute list after the enum's `}` as for structs, and when it has `attr_mode`, give
the enum the integer type of that mode (as `enum : T` does). The related packed-enum-attribute-ignored.md wants the
same hook for `packed`.

**Fix complexity:** S
