# -Wlifetime slot check: a ternary of two locals' addresses is followed as neither (and as one in the prepass)

**Status:** open · **Severity:** correctness (false positive, false negative) · **Found:** 2026-12-03 (manual review of tcc_ir_slot_check) · **Reported by:** claude-sonnet-5-5

## Summary

`rel(c ? &x : &y)` makes one temp that is assigned in both arms (`T5 <-- Addr[x]` / `T5 <-- T4`). The prepass in
`tcc_ir_slot_check` keeps one address per temp, the last definition in instruction order (`pfa[dpos] = a`), so only one of the
two locals is looked at; `sc_block` keeps the temp's address per block and loses it at the join. Result: correct programs get
leak reports on both locals, and an owned out-parameter filled through the ternary is never reported.

## Reproducer

`out/q02.c` (false positive; every owned member is freed exactly once on both paths):

```c
void rel(drop struct box *b);
void f(int c)
{
  struct box x = undefined;
  struct box y = undefined;
  x.buf = malloc(4);
  y.buf = malloc(4);
  rel(c ? &x : &y);
  rel(c ? &y : &x);
}
```

```
$ armv8m-tcc -ccompat -Wlifetime -c -O0 out/q02.c -o /dev/null      (same at -O1, -O2, -Os)
q02.c:20: warning: 'x.buf' leaks: it still owns memory at the end of its scope
q02.c:20: warning: 'y.buf' leaks: it still owns memory at the end of its scope
```

`out/z05.c` (false negative): `fillp(c ? &x.buf : &y.buf);` with `void fillp(out char *?owned *pp)`, nothing freed. No output at
-O0..-Os. The same call with `fillp(&x.buf)` (`out/z06.c`) says `'x.buf' leaks: it may still own memory at the end of its
scope`.

## Root cause

source/ir/lifetime.c: tcc_ir_slot_check, lines 12625-12629 (`pfa[dpos] = a`, overwritten by the second arm), 12646-12680 (the
FUNCPARAMVAL `touch`/escape decision is taken for the last address only); callee sc_block keeps `tfa[pos]` per block.

## Likely fix

A temp defined more than once (count definitions of each temp in the prepass) never gets a followed address: every address that
reaches it escapes (`SC_ESCAPE(a, 1)` for each definition), so both locals are "not followed" and said.

Missing condition: a temp that holds an address on several paths must escape every local it may hold, not the last one.

**Fix complexity:** S
