# `defer_static_data` drops `#pragma pack` state, mis-sizing anonymous structs in deferred static initializers at `-O1`+

**Status:** open · **Severity:** correctness (miscompile at -O1, -O2, -Os) · **Found:** 2026-12-16 (review of `defer_static_data`) · **Reported by:** Antigravity, 2026-12-16

## Summary

Under `-O1`/`-O2`/`-Os` (`opt_drop_unused_statics`), `defer_static_data` defers parsing a file-scope `static` object's initializer until the end of the TU without saving the active `#pragma pack` stack. Any anonymous `struct`/`union` inside the initializer (`sizeof`, `offsetof`, compound literal) is laid out under the end-of-TU pack state rather than the `#pragma pack` state at the declaration.

## Reproducer

`out/t04_defer_pack.c`:
```c
#include <stdio.h>
#include <stddef.h>

#pragma pack(push, 1)
static int packed_sz = (int)sizeof(struct { int a; char b; });
static int packed_off = (int)offsetof(struct { int a; char b; }, b);
struct PackedS { int a; char b; };
static struct { int a; char b; } packed_s = { 10, 20 };
static void *packed_cl = &(struct { int a; char b; }){ 10, 20 };
#pragma pack(pop)

static int unused_arr[] = { 1, 2, 3, 4 };
static int used_arr[] = { 10, 20, 30 };

struct Flex { int n; int data[]; };
static struct Flex flex_s = { 2, { 7, 8 } };

__attribute__((noinline))
int read_vals(void)
{
  return packed_sz * 1000 + packed_off * 100 + packed_s.b + ((struct PackedS *)packed_cl)->b + used_arr[1] + flex_s.data[1];
}

int main(void) { printf("%d %d\n", read_vals(), (int)sizeof(unused_arr)); return 0; }
```
- Hosts (`clang`, `gcc`) and `tcc -O0`: `5468 16`
- `tcc -O1`, `-O2`, `-Os` (judge verdict `hit`): `8468 16` (`packed_sz` became `8` instead of `5`)

## Root cause

Pass: none (front end, `-fdrop-unused-statics` enabled at `-O1`+). `source/frontend/gen/decl/decl.c:defer_static_data` (lines 1995-2006) allocates `DeferredData` without calling `pp_pack_snapshot(tcc_state)`, and `define_deferred_data` (`decl.c:2030-2036`) replays the saved initializer tokens without calling `pp_pack_enter` / `pp_pack_leave` (unlike `save_function_body` and `define_deferred_function`).

Missing condition: `DeferredData` must snapshot the `#pragma pack` stack in `defer_static_data` and restore it around the replay in `define_deferred_data` (and `check_dropped_deferred_data`).

## Regression lock

None.

## Likely fix

Add `int *pack;` to `DeferredData`, populate it with `pp_pack_snapshot(tcc_state)` in `defer_static_data`, wrap `define_deferred_data` and `check_dropped_deferred_data` with `pp_pack_enter` / `pp_pack_leave`, and free `d->pack` on cleanup.

**Fix complexity:** S
