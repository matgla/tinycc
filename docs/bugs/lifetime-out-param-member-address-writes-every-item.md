# -Wlifetime: `&s.q` (or `&a[1]`) given to an owned out-parameter "writes" every owned item of the local: false leak of `s.p`

**Status:** open · **Severity:** correctness (checker false positive: false leak error) · **Found:** 2026-12-09 (Opus verification of the Sonnet review of `lt_slot_items`) · **Reported by:** claude-opus-5-5 (program and verification)

## Summary
A struct or array local with several owned items, one of them owning memory: passing the address of ANOTHER item, at a
constant offset, to an `out T *?owned *` parameter reports the owning item as leaked "when it is written through its
address", although its address was never taken. With a variable index (`&a[i]`) or with two separate locals the program
is accepted. The slot check selects every item of the local whose object (`base`, `base_size`) contains the address,
not the item at that address.

## Reproducer
`out/o1.c`:
```c
// diag: -Wlifetime
#pragma yasc
char *?owned malloc(unsigned long n);
void free(drop void *?owned p);
void put(out char *?owned *slot, char *?owned v);
struct two { char *?owned p; char *?owned q; };
void s(void);
void s(void)
{
  struct two t = {nullptr, nullptr};
  t.p = malloc(4);
  put(&t.q, malloc(8));   /* writes t.q only */
  free(move(t.p));
  free(move(t.q));
}
void k(void);
void k(void)
{
  char *?owned a[2] = {nullptr, nullptr};
  a[0] = malloc(4);
  put(&a[1], malloc(8));  /* writes a[1] only */
  free(move(a[0]));
  free(move(a[1]));
}
void u(void);
void u(void)
{
  struct two t = {nullptr, nullptr};
  put(&t.q, malloc(8));   /* t.p stays null */
  t.p = malloc(4);
  free(move(t.p));
  free(move(t.q));
}
```
| | diagnostics |
|---|---|
| expected | none (every item is freed once; t.q / a[1] were null when written) |
| tcc -O0 / -O1 / -O2 / -Os -Wlifetime | line 12: error: 't.p' leaks: it still owns memory when it is written through its address; line 21: error: 'a[0]' leaks: ... ; line 30: error: 't.p' leaks: it may still own memory when it is assigned again (judge `o0`) |

Two symptoms of one cause: the items of the local that do not lie at the address are (1) reported as leaked when they
own (`s`, `k`), and (2) set to "owns" after the call although nothing was written into them, so a later assignment of a
null item (`u`, line 30) is a false "may still own" leak.

`out/c1.c` (an inlined `put(&b.p[1], ...)` at line 16) shows the same at -O0 (line 17, "'b.p[0]' leaks: it may still own
memory when it is assigned again"); at -O1 it adds "'b.p[0]' is not set when its struct is handed to 'put'" on line 16
(the inlined form, also the whole struct for one member; not separated further).

Controls (same results at -O0 and -O2): `char *?owned x, y; x = malloc(4); put(&y, malloc(8));` is accepted;
`put(&a[i], ...)` with `a[0]` owning is accepted (the variable-index path writes only the element's item); with `a[1]`
owning, `put(&a[1], ...)` correctly reports `'a[1]' leaks`.

## Root cause
Pass: none (the -Wlifetime slot check, sc_block). source/ir/lifetime.c lines 11982-11990 (the `outown` argument branch):
```c
int vx = sc_addr(c, src1, &off) ? -1 : sc_ix_addr(c, src1);
...
for (x = vx >= 0 ? vx : 0; x < (vx >= 0 ? vx + 1 : c->ni); x++)
  if (!c->untracked[x] && (vx >= 0 || (c->it[x].base <= off && off < c->it[x].base + c->it[x].base_size)))
    { if ((call->outown_out >> k) & 1) sc_leak(c, x, line, "when it is written through its address"); ... }
```
`base`/`base_size` are the whole local's frame offset and size (IRLtSlot, tccir.h:676-677, filled by lt_slot_items), so
for `&t.q` every owned item of `t` is taken as written (reported if it owns, then set to owning: `c->cur[x] = SC_OWN | ...`). The item's own offset (`c->it[x].off`)
is not compared. (Read from the source and matched by the controls above; not confirmed with a debugger.)

Missing condition: at a constant offset, only the items inside the out-parameter's target (`off <= it.off < off +
sizeof target`, here the one item with `it.off == off`) are written; the other items of the same local keep their state.

## Regression lock
none

## Likely fix
In that branch, when `sc_addr` gave an offset, select items with `it[x].off >= off && it[x].off < off + target size`
(the target size from the callee's parameter type; at least `it[x].off == off` for a pointer-to-owned target), keeping
the whole-local range only for a target that is the whole object (`out struct two *`).

**Fix complexity:** S
