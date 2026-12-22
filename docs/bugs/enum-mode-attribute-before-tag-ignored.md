# `enum __attribute__((mode(QI))) E {...}` does not change the enum type: `sizeof(enum E)` stays 4

**Status:** open · **Severity:** correctness (layout / ABI) · **Found:** 2026-12-22 (variant check while fixing `enum-mode-attribute-ignored.md`) · **Reported by:** muse-glimmer

## Summary
GCC applies a `mode` attribute written before an enum's tag to the enum type itself: `enum E` becomes 1 byte
everywhere it is used. tcc's `struct_decl_head` parses the attribute into the declaration's `AttributeDef`
(`source/frontend/gen/decl/struct.c:1206`), but `struct_decl_enum_body` only consults that attribute for
`packed`, not for `attr_mode`, so the enum keeps its default 4-byte type. This is the before-tag placement;
the after-`}` placement is fixed separately (`enum-mode-attribute-ignored.md`).

## Reproducer
```c
#include <stdio.h>
enum __attribute__((__mode__(__QI__))) E { A, B };
int main(void) { printf("%d\n", (int)sizeof(enum E)); return 0; }
```
| | output |
|---|---|
| gcc | `1` |
| tcc -O0 | `4` |

Front end, so every -O level.

## Root cause
- source/frontend/gen/decl/struct.c: `struct_decl_enum_body` reads `ad->a.packed` (the before-tag attribute)
  but never `ad->attr_mode` when choosing the enum's integral type at `enum_done`.

## Regression lock
none

## Likely fix
In `struct_decl_enum_body`, apply a before-tag `attr_mode` (like the trailing one) to the enum type at
`enum_done`, unless an explicit `enum : T` base type is present.
