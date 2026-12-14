# -Wlifetime slot check: a local struct moved out by value (return, `*r = b`, by-value argument) is reported as leaking

**Status:** open · **Severity:** correctness (false positive) · **Found:** 2026-12-03 (manual review of tcc_ir_slot_check) · **Reported by:** claude-sonnet-5-5

## Summary

`struct box c = b;` into a local moves `b`'s owned members (`out/p04.c`: a later `free(b.buf)` is "used after it was moved").
`return b;`, `*r = b;` and `g(b)` (by-value struct argument) take the whole struct, but the owned member is still counted as
owned at the end of the scope. `return move(b)` is an error ("move of a pointer that owns nothing"), so there is no spelling
that is accepted. A compound literal `return (struct box){malloc(4), 1};` is clean (`out/p13.c`).

## Reproducer

`out/p11.c`:

```c
struct box mk(void)
{
  struct box b = undefined;
  b.buf = malloc(4);
  b.n = 1;
  return b;
}
```

```
$ armv8m-tcc -ccompat -Wlifetime -c -O0 out/p11.c -o /dev/null      (same at -O1, -O2, -Os)
p11.c:17: warning: 'b.buf' leaks: it still owns memory at the end of its scope
```

`out/p14.c`: `void mk(out struct box *r) { ... *r = b; }` gives the same. `out/p06.c`: `g(b)` with `void g(struct box b)` (line 24 is this case; line 17 is the same false leak for the returned-struct helper earlier in the file).

## Root cause

source/ir/lifetime.c: sc_block lines 12008-12014 (RETURNVALUE: `sc_value` is an item only for pointer values, a struct operand is
none) and 12015-12040 (STORE: a struct copy from a local is not a move of its items); tcc_ir_slot_check prepass does not
escape or mark a local whose whole value (not address) is read as a struct.

## Likely fix

Treat a read of a whole followed struct/array operand (not at a member offset) as a move of every owned item it holds, as the
local-to-local copy already does; at `RETURNVALUE`, only when the function's result may own.

Missing condition: reading a followed local as a whole struct value moves its owned items wherever the value goes.

**Fix complexity:** M
