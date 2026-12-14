# `_Generic(e, enum E: 1)` and an unnamed `enum E : 5;` bit-field are refused: `enum type expected`

**Status:** open · **Severity:** correctness (rejects valid) · **Found:** 2026-12-13 (verification of the `unary_primary` pack) · **Reported by:** claude-opus-5-5 (program and verification)

## Summary
After `enum TAG` a `:` is always read as the C23 fixed underlying type (`enum E : type`). In a `_Generic` association
and in an unnamed bit-field the `:` belongs to the enclosing syntax, so valid C11 code does not compile.

## Reproducer
`out/en.c` (judge `error`):
```c
#include <stdio.h>
enum E { A, B };
int main(void){ enum E e = B; printf("%d\n", _Generic(e, enum E: 1, default: 3)); return 0; }
```
`out/en2.c` (judge `error`) has `struct S { int a : 3; enum E : 5; int b : 3; };`.

| | `en.c` | `en2.c` |
|---|---|---|
| gcc (gnu17, gnu23), clang (gnu17, c23) | `1` | `1 2` / `4` |
| tcc -O0, -O1, -O2, -Os | `en.c:3: error: enum type expected` | `en2.c:3: error: enum type expected` |

With `-std=c11` tcc gives the same error. Through a typedef (`ET: 1`) or as `enum E *: 1` it is accepted (`out/en3.c`).

## Root cause
Pass: none (front end).
source/frontend/gen/decl/struct.c:1255-1256 (`struct_decl_head`): `if (tok == ':') bt = ut = struct_decl_enum_base();`, and
`struct_decl_enum_base` (1145-1154) errors when no integer type follows.
Missing condition: the `:` starts an underlying type only when a type specifier follows it.

## Regression lock
none

## Likely fix
Look at the token after `:`; when it does not start a type, leave the `:` alone and take `enum E` as a plain use of the
tag (as gcc does). `_Generic(e, enum E: (int)1)` and a bit-field width in parentheses must stay accepted.

**Fix complexity:** S
