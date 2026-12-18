# `tir_emit_struct` emits trailing padding after a flexible array member

**Status:** open · **Severity:** correctness (debug tool: the saved IR file does not compile) · **Found:** 2026-12-16 (group review of `source/ir/tir.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary
When a non-natural struct (e.g. with `__attribute__((aligned(8)))`) ends with a flexible array member (`char flex[];`) whose offset is smaller than `s->c`, `tir_emit_struct` leaves `cur` at `flex`'s offset (because `type_size` returns `< 0`) and then emits `char __tir_pad0[s->c - cur];` after `char flex[];`. A flexible array member followed by another field is rejected by C and TinyCC.

## Reproducer
`out/b_flex_pad.c` (`// judge: tir`):
```c
// judge: tir
#include <stdio.h>

struct __attribute__((aligned(8))) FlexPad {
  int a;
  char b;
  char flex[];
};

__attribute__((noinline)) int f(struct FlexPad *p)
{
  return p->a + p->b + p->flex[0] + (int)sizeof(struct FlexPad);
}

int main(void)
{
  struct { struct FlexPad h; char extra[4]; } buf = { { 10, 20 }, { 30, 0, 0, 0 } };
  printf("%d\n", f(&buf.h));
  return 0;
}
```
Saved `f.c`:
```c
struct FlexPad
{
  int a;
  char b;
  char flex[];
  char __tir_pad0[3];
} __attribute__((packed, aligned(8)));
```
- `-O0`, `-O1`, `-O2`, `-Os`: `judge` verdict `hit` (`rejected`: `f.c:8: error: flexible array member 'flex' not at the end of struct`).

## Root cause
Pass: none (the IR writer). `source/ir/tir.c`: `tir_emit_struct` (lines 642-655) does not check whether the last member is an unsized flexible array (`sz < 0` / `m->type.t & VT_ARRAY && m->type.ref->c < 0`) before appending `char __tir_padN[s->c - cur];` at lines 653-654.
Missing condition: trailing explicit padding must not be emitted after a flexible array member (padding before `aligned(s->r)` is already supplied by `aligned(s->r)` if emitted before `flex[]` or by `aligned(s->r)` itself when `flex[]` sits at offset `cur`, or `char __tir_padN[]` cannot follow `flex[]`).

## Regression lock
none

## Likely fix
In `tir_emit_struct`, when `!natural` and the last non-void member is a flexible array (`(m->type.t & VT_ARRAY) && m->type.ref->c < 0`), do not emit a `__tir_pad` member after it (`aligned(s->r)` on the closing `}` already rounds `sizeof` up to a multiple of `s->r`; if `m->c` itself is already `cur` and `s->r` suffices, no extra pad field is needed, or if `s->c` exceeds `((cur + s->r - 1) & -s->r)`, emit the pad before `flex[]` only when `flex`'s offset allows).

**Fix complexity:** S
