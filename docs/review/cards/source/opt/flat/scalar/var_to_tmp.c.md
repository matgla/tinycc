# source/opt/flat/scalar/var_to_tmp.c

## `tcc_ir_opt_var_to_tmp`

- hash: 8d83837b91
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  For a single-def INT32 local VAR whose only reads are "T <- V (lval ASSIGN)" or lval FUNCPARAMVAL/VOID in the straight-line region after the def, retargets the def to a fresh TEMP and turns those reads into register copies. Returns the number of rewritten reads.

**Needs.**
1. V has exactly one def and no other kind of use (src2, non-lval src1, other op) anywhere in the function.
2. V's address is not taken, not volatile, not wide/float (def btype INT32, interval flags).
3. The def op writes a plain value (allowlist), so flipping its dest to a TEMP keeps its meaning.
4. Every read of V lies in the region after the def that the scan covers, and the def reaches each read on every path (no label in the region entered from a path that skips the def or holds an older V).
5. The TEMP's live interval covers every read (including reads in a loop that re-enters the region after a backedge).
6. Read width/signedness equals the def width (btype checked; is_unsigned copied).
7. The region stops at calls/jumps, so no value in a caller-saved register is assumed across them.

**Checked by.**
1. lines 79-129 (bad_use, def_idx -2), 145.
2. lines 163, 176 (but the VAR's own addr-taken use is a src1 non-lval = bad_use, line 116).
3. lines 186-188; dest rewritten at 276-278.
4. line 204-206 and 265 (use count equals the global count) bound the region to straight-line code; labels are NOT tested (the scan has no TCCIR_OP label check), so a read after a label is accepted. Whether the def reaches it is NOTHING beyond "single def".
5. NOTHING (the interval of the new TEMP comes from later liveness; not examined).
6. line 245, 277, 285.
7. lines 204-209.

**Tried.**  4 and 5: the function is dead code. No pass calls tcc_ir_opt_var_to_tmp (grep over source/include: only the declaration in opt.h, the unity include and unit tests tests/unit/arm/armv8m/test_opt_var_to_tmp.c). docs/plans/opt_pass_merge_and_loop_reduction.md line 515 says var_to_tmp was "removed in A4" (zero effect on all corpora). Three programs (loop with a use after a label, goto into the region, calls in a loop) were judged: "missed", 0 of 143 lines ran, as expected. No wrong-code can come from it in a compiler run.

**Open.**  Nothing ran, so conditions 4 and 5 are only read, not tested. If the pass is ever re-enabled: labels in the scan region and the TEMP interval across a backedge need a test first. Cleanest option: delete the file, the opt.h declaration and the unit tests. Whole function (lines 19-295) was read.
