# param_home_fwd forwards and drops the home of a by-value struct that a nested function shares

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (second reading of the card of `tcc_ir_opt_param_home_fwd`) · **Reported by:** claude-opus-5-5

## Summary

The words of a by-value struct parameter are taken as unchanged, and their entry stores as dead, when no instruction of the **same
function** writes them or takes their address. A nested function reaches them through the static chain, without any such
instruction. Wrong code at -O1, -O2 and -Os, whether the nested function writes the struct or only reads it.

## Reproducer

The nested function writes:

```c
#include <stdio.h>
struct S { int a, b; };
__attribute__((noinline)) int f(struct S s, int n) {
  __attribute__((noinline)) void w(int i) { s.a += i; }
  int r = 0;
  for (int i = 0; i < n; i++) { w(i + 1); r += s.a; }
  return r * 100 + s.b;
}
int main(void) { struct S s = {4, 5}; printf("%d\n", f(s, 3)); return 0; }
```

`2205` at -O0 and in gcc (-O0, -O2), `1205` at -O1, -O2 and -Os.

The nested function only reads; both stores go and it reads uninitialised stack:

```c
#include <stdio.h>
struct S { int a, b; };
__attribute__((noinline)) int f(struct S s, int n) {
  __attribute__((noinline)) int w(int i) { return s.a * i + s.b; }
  int r = 0;
  for (int i = 0; i < n; i++) r += w(i + 1);
  return r;
}
int main(void) { struct S s = {4, 5}; printf("%d\n", f(s, 3)); return 0; }
```

`39` at -O0 and in gcc (-O0, -O2), `-1878853936` at -O1, -O2 and -Os.

A struct split between registers and the stack, so that the saved value is a TEMP (`phf_stack_word_load`):

```c
#include <stdio.h>
struct S { int a, b, c; };
__attribute__((noinline)) int f(int x, int y, struct S s, int n) {
  __attribute__((noinline)) void w(int i) { s.c += i; }
  int r = x + y;
  for (int i = 0; i < n; i++) { w(i + 1); r += s.c; }
  return r;
}
int main(void) { struct S s = {4, 5, 6}; printf("%d\n", f(1, 2, s, 3)); return 0; }
```

`31` at -O0 and in gcc (-O0, -O2), `21` at -O1, -O2 and -Os. This one needs `-fno-pic` (run.py passes it): without it the call budget is
one register smaller and the pass declines.

Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O1"`. All three are right at -O2 with
`TCC_DISABLE_PASS=param_home_fwd`. clang has no nested functions, so no sanitizer ran; the programs access initialised ints only.

## Root cause

The first program, before and after the pass (-O2):

```
0000: StackLoc[-8] <-- P0 [STORE]              NOP
0001: StackLoc[-4] <-- P1 [STORE]              NOP
0008: SET_CHAIN
0009: CALL w                                   writes StackLoc[-8] of this frame
0010: V1 <-- V1 ADD StackLoc[-8]               V1 <-- V1 ADD P0
```

`source/opt/flat/memory/entry_store_prop.c`, `tcc_ir_opt_param_home_fwd`: the early return (1664) asks for inline asm, label addresses
and returns-twice calls, not for nested functions. The scan for other references looks at the instructions of this function only.
With a call in the function the pass runs only if the candidates fit the call budget, which is why the programs have a loop.

Missing condition: **no other function names the homes through the static chain**.

## Regression lock

None.

## Likely fix

In the early return, the test other passes use (`struct_arg_split.c:463`, `dead_vla.c:380`):
`ir->has_static_chain || ir->captured_count > 0 || tcc_state->nb_nested_funcs > 0`. Not built or tested. Tests: all three programs.
The same omission in another pass: [licm-slot-read-ignores-static-chain.md](licm-slot-read-ignores-static-chain.md).

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: The early return of tcc_ir_opt_param_home_fwd in entry_store_prop.c needs the static-chain test other passes already use (has_static_chain, captured_count, nb_nested_funcs).)
