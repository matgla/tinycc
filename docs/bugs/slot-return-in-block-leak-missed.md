# -Wlifetime slot check: `return`, `break`, `goto` out of a block do not report the block's owned members

**Status:** closed (fixed in `source/ir/lifetime.c`: `sc_sel` accepts `-2` on function exit so inner-block owned members are checked on `return`; outgoing jump edges crossing `c->end[x]` report leaks for those scopes) · **Severity:** correctness (false negative: leak) · **Found:** 2026-12-03 (manual review of tcc_ir_slot_check) · **Reported by:** claude-sonnet-5-5

## Summary

An item's scope end is one instruction (`c.end[x]`, from the frame object). A leak is said at that instruction, when the block
ends by falling through, and at `return` only for items whose scope is the whole function (`sc_sel(c, x, -1)`: `end < 0 || end >=
n`). A `return`, `break` or `goto` that leaves an inner block with an owned member still set reports nothing. A plain
`char *?owned b` in the same place is reported (`out/x02.c`, `out/w01.c`).

## Reproducer

`out/x03.c`:

```c
void f(int n)
{
  while (1)
  {
    struct box b = undefined;
    b.buf = malloc(4);
    if (n)
      return;          /* b.buf leaks here */
    free(b.buf);
  }
}
```

```
$ armv8m-tcc -ccompat -Wlifetime -c -O0 out/x03.c -o /dev/null      (same at -O1, -O2, -Os)
(no output)
```

`out/x02.c` (`char *?owned b = malloc(4);` in the same loop) gives `x02.c:17: warning: 'b' leaks: it still owns memory at return`.
The same silence for `break` (`out/v04.c`, struct local in a `for` body, `if (k == 2) break;` before the free) and `goto` out of a
block (`out/w04.c`). `out/x01.c` (return at function scope) is reported, because the end of the function is the item's scope end.

## Root cause

source/ir/lifetime.c: tcc_ir_slot_check lines 12737-12753 (one `end` per item); sc_leak_point / sc_sel (11829) called from
sc_block at "leaving the function" (12179-12190) selects only items with no inner scope end; a jump that crosses a scope end
(JUMP/JUMPIF whose target is outside the item's frame range) is not a leak point at all.

## Likely fix

At every block edge and at `return`, treat an item as leaving when the edge goes from an instruction inside its scope to one
past `c.end[x]` (or to the function's end): call the leak check for exactly those items on that edge. The frame object's start
and end instruction are already there (`o[3] >> 4` is the end; take the start too).

Missing condition: every exit from an item's scope (return, break, continue, goto), not only falling off its end, reports what it still owns.

**Fix complexity:** M
