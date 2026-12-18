# `tir_write_decls` emits two block-scoped structs with the same tag under the same file-scope name

**Status:** open · **Severity:** correctness (debug tool: the saved IR file does not compile) · **Found:** 2026-12-16 (group review of `source/ir/tir.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`tir_note_struct` collects struct `Sym *` pointers by pointer identity, and `tir_write_decls` only assigns unique `__tir_sN` names to anonymous structs (`(s->v & ~SYM_STRUCT) >= SYM_FIRST_ANOM`). When a function defines or uses two distinct block-scoped structs with the same tag name `struct S`, `tir_write_decls` and `tir_emit_struct` emit both at file scope as `struct S`, and the loader rejects the redefinition.

## Reproducer
`out/b_dup_struct_tag.c` (`// judge: tir`):
```c
// judge: tir
#include <stdio.h>

__attribute__((noinline)) int f(int x)
{
  int r = 0;
  {
    struct S { int a; } s = { x };
    r += s.a + (int)sizeof(s);
  }
  {
    struct S { int a; int b; } s = { x, x + 1 };
    r += s.a + s.b + (int)sizeof(s);
  }
  return r;
}

int main(void)
{
  printf("%d\n", f(5));
  return 0;
}
```
Saved `f.c` emits `struct S;` twice and `struct S { int a; };` followed by `struct S { int a; int b; };`.
- `-O0`, `-O1`, `-O2`, `-Os`: `judge` verdict `hit` (`rejected`: `f.c:11: error: struct/union/enum already defined`).

## Root cause
Pass: none (the IR writer). `source/ir/tir.c`: `tir_write_decls` (lines 885-904) renames only anonymous struct symbols (`(s->v & ~SYM_STRUCT) >= SYM_FIRST_ANOM`) and never checks whether two entries in `w->structs` share the same tag token `s->v`.
Missing condition: two distinct `Sym *` entries in `w->structs` must not be emitted with the same tag name.

## Regression lock
none

## Likely fix
In `tir_write_decls` (lines 885-895), also rename any `w->structs[i]` whose `s->v` equals an earlier `w->structs[j]->v` (`j < i`) to `__tir_s%d` (saving its original `s->v` in `w->anon_v[i]` so `tcc_ir_tir_save` restores it afterward).

**Fix complexity:** S
