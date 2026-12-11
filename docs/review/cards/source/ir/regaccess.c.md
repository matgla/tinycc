# source/ir/regaccess.c

## `tcc_ir_w1c_check`

- hash: 64e2a59e3c
- status: draft
- report: w1c-store-through-local-pointer-false-error.md, w1c-loc-table-overflow-misses-error.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Walks the CFG tracking which bits of locals/temps still hold a volatile register read, and errors on a noted store that writes a w1c field back as read; then frees the notes.

**Needs.**
1. Every frame word/variable the walk reads or writes has a location slot (table not full).
2. Any write to a local's word (also through a pointer to it) updates or invalidates that word's state.
3. Temps' state is complete after the fixpoint (round cap 8).
4. Operators propagate "holds a read" bits conservatively (shifts by variable amount, etc.).
5. Frame-address resolution (ra_def window 32, depth 6) either succeeds or falls back conservatively.
6. State merges at joins are a union over all predecessors, incl. back edges.
7. Memory freed once on every path; early returns free notes.

**Checked by.**
1. NOTHING (ra_loc line 102 returns -1; callers treat as 0)
2. ra_instr 390-396 only for resolved frame words; NOTHING for pointer stores
3. 480-503 (loop to fixpoint, 8 rounds; cap silently ends)
4. NOTHING for SHL/SHR/SAR by a variable (ra_result 260-263 returns 0)
5. 136-137 returns -1 (silently no tracking: false negative only)
6. 494-496, 504-506
7. 423, 428, 519-521

**Tried.**
- a1/a5: store through `p = &v` clears irq -> false error (bug 1).
- a2 vs c100/c240: 300 words overflow loses the error (bug 2); 100/240 fine.
- a3: loop with irq cleared after the store: error reported correctly at line 14. Judge `o0` only because tcc also gives the correct `8: warning: 'f' defined but not used` (the program's own unused static f has no expect line): not a bug.
- a4: `(s >> k) | 1` with variable k (line 12) not reported: by design (file comment, regaccess.c:23-25: only a shift by constant 0 keeps the read bits; ra_result 260-263), k may be anything; this is the judge's `o0` on a4, not a bug. `s * 1` (g, line 18) IS reported (the multiply by 1 is gone before the check), as the program expects.

**Open.**  The check runs on the raw IR before any pass (regaccess.c:17-18, file comment), so -O0 verdicts cover every level (checked by hand: a5 at -O1/-O2/-Os, a2/c100/c240 at -O1: same as -O0). Round cap 8, ra_def 32-instruction window, depth 6 and the IR_W1C_WORDS=16 limit (line 469) not attacked. FUNCPARAMVAL memmove paths only lightly covered.
