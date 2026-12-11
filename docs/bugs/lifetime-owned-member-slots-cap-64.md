# -Wlifetime: owned members of local structs beyond the 64th in a function are silently not checked

**Status:** open · **Severity:** correctness (checker false negative) · **Found:** 2026-12-03 (review of tcc_ir_lifetime_check) · **Reported by:** claude-sonnet-5-5

## Summary
Each local `struct s { char *owned a; ... }` takes one slot; after 64 slots the next struct's owned member is not followed at all:
its leak is not reported and nothing is said.

## Reproducer
`out/slots_64.c` (64 structs, the last one never freed) and `out/slots_70.c` (70).
```
armv8m-tcc -ccompat -Wlifetime -c -O0 out/slots_64.c -o /dev/null
slots_64.c:137: warning: 's63.a' leaks: it still owns memory at return
armv8m-tcc -ccompat -Wlifetime -c -O0 out/slots_70.c -o /dev/null
(no output; same at -O2)
```
Plain `char *owned` locals have no such cap (300 and 3000 locals tested, leak reported).

## Root cause
source/ir/lifetime.c: lt_slot_items line 1291 (`ir->lt_nb_slots >= 64` returns) and line 1380 (`lt_nb_slots < 64`), outside
tcc_ir_lifetime_check but consumed by it (lt_fobjs / lt_slots). No diagnostic when the cap is hit.

Missing condition: a struct whose owned members were refused a slot must be reported as "not followed", like a variable whose address escapes.

## Likely fix
Say a -Wlifetime note when the cap refuses an owned item, or raise the cap (slots are an array grown by lt_grow already).

**Fix complexity:** S

## Second way

**Found:** 2026-12-09 (Sonnet review of `lt_slot_items`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

The same silent refusal in lt_slot_items, by its per-array cap instead of the 64-slot cap: an array member (or array) of
owned items with more than 16 elements gets no slot (source/ir/lifetime.c, lt_slot_items line 1324,
`t->ref->c > 0 && t->ref->c <= 16`; the branch is skipped and the function returns with nothing said). One struct with a
17-element `char *?owned` array is enough; no other locals are needed.

`out/arr17.c` (`out/arr16.c` is the same with `p[16]`):
```c
// diag: -Wlifetime
#pragma yasc
char *?owned malloc(unsigned long n);
struct box { char *?owned p[17]; };
void f(void);
void f(void)
{
  struct box b = undefined;
  b.p[0] = malloc(4);
} // expect-warning: leaks
int main(void) { f(); return 0; }
```
| | arr16.c (p[16]) | arr17.c (p[17]) |
|---|---|---|
| expected | line 10: leaks | line 10: leaks |
| tcc -O0 / -O1 / -O2 / -Os -Wlifetime | line 10: error: 'b.p[0]' leaks: it still owns memory at the end of its scope | **nothing** (judge `o0`) |

(Both also get `variable 'b' set but not used` on line 8, which gcc -Wall gives too; that is the programs' missing
expect line, not a bug.)

Missing condition: an owned item that lt_slot_items refuses (64-slot cap, the 16-element array cap, depth > 4) must be
reported as "not followed", never dropped silently. A fix that only notes the 64-slot cap at line 1291 leaves this one.
