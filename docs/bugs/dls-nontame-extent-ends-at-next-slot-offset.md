# dead_local_slot_elim bounds a non-tame slot by the next recorded offset, which need not start an object: a BLOCK_COPY into the rest of the object is deleted

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of tcc_ir_opt_dead_local_slot_elim) · **Reported by:** claude-sonnet-5-5

## Summary
`ts.end[t]` of a slot is the nearest higher offset of any entry in the tame table (lines 972-988), taken as "a confirmed
allocation start". The table also holds the offset of every address-of that stays in the IR, `&buf[8]` included. A slot whose
address escapes (`h(buf, ...)`) then covers only `[buf, buf+8)`; `dls_nontame_overlaps` (1144) lets the BLOCK_COPY at
`buf+8` pass and the "no later read" test deletes it, although the callee reads `buf[9]`.

## Reproducer
`out/e1.c` (judge: hit, -O1/-O2/-Os give 6, tcc -O0 and the hosts give 101):
```c
__attribute__((noinline)) int h(const char *s, int i) { return s[i]; }
__attribute__((noinline)) int f(char *ext)
{
  char buf[32];
  int eq = (buf + 8 == ext);      /* &buf[8]: a tame seed (CMP) */
  strcpy(buf + 8, "hello");       /* str_strcpy makes a BLOCK_COPY to StackLoc[-28] */
  return h(buf, 9) + eq;          /* &buf escapes: StackLoc[-36] non-tame */
}
```
IR before: `StackLoc[-28] <-- ... BLOCK_COPY #6`, after dead_local_slot: `NOP`. The slot at -36 is non-tame with end -28.

## Root cause
source/opt/flat/memory/dead_local_slot.c: tcc_ir_opt_dead_local_slot_elim, lines 972-988 (extent from the next table offset)
and 1126-1159 (the BLOCK_COPY block uses only `dls_nontame_overlaps`, no `any_nontame`).
Missing condition: the end of a non-tame slot's reach is the end of its frame object, not the next offset in the table.

## Regression lock
none.

## Likely fix
Use tcc_ir_frame_object_at (as the yf block at 964 does) for the extent, or give the BLOCK_COPY block the `!any_nontame` gate
that the STORE blocks have.

**Fix complexity:** S
