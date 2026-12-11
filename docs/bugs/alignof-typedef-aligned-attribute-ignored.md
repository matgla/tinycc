# `_Alignof(T)` / `__alignof__(T)` of a typedef declared `aligned(N)` ignores the attribute (arrays and scalars)

**Status:** open · **Severity:** correctness (wrong value, front end, every level) · **Found:** 2026-12-11 (Sonnet review of `type_size`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`typedef int AI[3] __attribute__((aligned(16)));` (also the leading `__attribute__((aligned(16))) typedef int AI[3];`
form): `_Alignof(AI)` is 4 in tcc, 16 in gcc and clang. The struct layout (`struct { char c; AI a; }`) does honour 16,
so the type name and its use disagree. Not specific to arrays: `typedef int I16 __attribute__((aligned(16)));` gives
`_Alignof(I16)` 4 as well (gcc, clang: 16).

## Reproducer
out/b2.c (out/b3.c for the leading-attribute form, out/a3.c line 4):
```c
#include <stdio.h>
#include <stddef.h>
typedef int AI[3] __attribute__((aligned(16)));
struct Q { char c; AI a; };
int main(void){
 printf("%d %d\n",(int)sizeof(struct Q),(int)offsetof(struct Q,a));
 printf("%d %d\n",(int)sizeof(AI),(int)_Alignof(AI));
 return 0;}
```

| | output |
|---|---|
| hosts (judge: clang ASan/UBSan, clang -O2, gcc -O2) | `32 16` / `12 16` |
| tcc -O0, -O1, -O2, -Os (QEMU, judge `o0` + `tcc_run`) | `32 16` / `12 4` |

Scalar form (verifier, `tcc_run` -O0): `typedef int I16 __attribute__((aligned(16)));` `_Alignof(I16)`, `_Alignof(AI)`,
`__alignof__(AI)`: gcc -m32 `16 16 16`, tcc `4 4 4`.

## Root cause
Pass: none (front end).
- A typedef's `aligned` lives in the typedef Sym's attributes (`s->a.aligned`), copied into the AttributeDef of a
  declaration that uses the name (source/frontend/gen/decl/btype.c:892 `sym_to_attr(ad, s)`); that is how the struct member gets 16
  (struct.c:233 `f->a.aligned`).
- source/frontend/gen/expr/unary.c:314-318 (`unary_paren_type`, from sizeof/alignof): for `_Alignof(type-name)` the
  parsed AttributeDef is dropped; only the CType is pushed (`vpush(type); return PAREN_SIZEOF;`).
- source/frontend/gen/expr/primary.c:538-544: `_Alignof` takes `type_size(&type, &align)` and overrides it only from
  `vtop[1].sym->a.aligned` when the operand had VT_SYM (a global object), never from the type name's attributes.
  `type_size` (size.c) itself has no access to the typedef's attribute: a CType does not carry it.
Missing condition: `_Alignof` / `__alignof__` of a type name takes the `aligned` attribute the type name's specifiers
carry (the max of it and the type's natural alignment).

## Regression lock
none

## Likely fix
Let the sizeof/alignof type path return the AttributeDef (or its `a.aligned`) with the type, and in the alignof
branch use `1 << (aligned - 1)` when it is larger than `type_size`'s alignment.

**Fix complexity:** S
