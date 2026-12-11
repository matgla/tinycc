# source/opt/flat/ipa/func_write_summary.c

## `tcc_ir_compute_func_write_summary`

- hash: 792167c8e6
- status: draft
- report: fws-misses-mla-accum-read.md, func-write-summary-misses-reads-and-rewrites.md, func-write-summary-ignores-asm-read.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Records, per pointer parameter, the bytes (below FWS_MAX_BYTES) that the function writes before it can read them; `dead_init_via_call` deletes caller stores to those bytes and `irexec.c: xv_call` trusts the same table.

**Needs.**
1. The body analysed is the body that runs (not replaceable).
2. The table key identifies one function for as long as the table lives.
3. A tracked vreg holds `param + offset` at every use (single definition).
4. A tracked vreg holds the parameter's value, not the address of its home.
5. The recorded index is the argument index at the call.
6. Every claimed store executes on every call that returns (straight-line prefix, no hidden entry or exit).
7. Every earlier read of the bytes through a visible operand is counted, whichever operand slot holds it.
8. Every earlier read through an untracked pointer, an index or asm blocks the claim.
9. A read is counted at its full width.
10. A write is claimed at no more than its stored width.
11. A store to the parameter's own home is not a store through it.

**Checked by.**
1. 106 (weak at the time of the call only; a `weak` declared after the body: NOTHING)
2. NOTHING (108 and 32 compare Sym pointers)
3. NOTHING (201 keeps the first mapping): report misses-reads-and-rewrites
4. 204/220: only ASSIGN, LOAD and ADD propagate, and `&P0` is another op in the dumps
5. NOTHING: report misses-reads-and-rewrites
6. 257, 263-266
7. NOTHING for the accumulator (271 visits src1 and src2): new report. src1/src2: 278-299
8. 325 for tracked other parameters only; otherwise NOTHING: both older reports
9. NOTHING beyond 289-291 (struct taken as 4; complex counted by its btype)
10. 317-321
11. 306 (the home store is printed as `P0 <-- #0`, not a dereference)

**Tried.**
- 1: not run (needs a second translation unit).
- 2: `nest.c` (yasc, two nested functions in two parents): same; line 109 never ran, so no Sym address was reused.
- 4: `addr.c`, `addr2.c`, `addr3.c`, `addr4.c` (`&p` stored or written through): same.
- 5: `sret.c` (hidden return pointer, two pointer parameters): same.
- 7: `mla.c`, `mla2.c`, `smla.c`, `two.c`: hit.
- 9: `cplx.c`, `cplx2.c`, `aggr.c` (complex and struct reads before a store): same; the copy became a call, which ends the scan, or no claim was made.
- 11: `home.c` (volatile pointer parameter): same.

**Open.**  Condition 2 for nested or otherwise short-lived Syms is attacked once, not guarded. Weak declared after the definition was not run. FMA/FMS/UMAAL accumulators were not tried. BLOCK_COPY and post-increment loads before a store were not tried.

## `fws_lookup`

- hash: 1faeddde5a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the stored summary whose key is exactly this Sym*, or NULL.

**Needs.**  none beyond the types (a miss is the safe answer; a stale hit would be unsafe).

**Checked by.**  tcc_ir_func_write_summary_clear_all at TU end (state.c) drops Sym* keys; an alias is another Sym, so it misses (safe).

**Tried.**  nothing beyond reading; the one caller that matters, dead_init_via_call, passes the call's callee Sym.

**Open.**  A weak flag set after the summary was computed (`#pragma weak f` after the body) keeps the summary; needs two TUs, not run.

## `fws_create`

- hash: 2925b9d684
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pushes a zeroed entry for sym on the list and returns its summary.

**Needs.**  none beyond the types (caller has checked no entry exists; mallocz zeroes num_params).

**Checked by.**  func_write_summary.c: tcc_ir_compute_func_write_summary line 108 does the lookup first.

**Tried.**  nothing; trivial.

**Open.**  nothing

## `tcc_ir_func_write_summary_clear_all`

- hash: eaf671cf1f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees every entry and empties the list.

**Needs.**  none beyond the types (next pointer read before free).

**Checked by.**  line 50 reads next before line 51 frees.

**Tried.**  nothing; trivial.

**Open.**  nothing

## `fws_get_param`

- hash: 3910443636
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the slot for param_idx in s, adding a zeroed one if room, else NULL.

**Needs.**
1. num_params never exceeds FWS_MAX_PARAMS.
2. A new slot starts with no must_write bits.

**Checked by.**  1: line 61. 2: line 65. Caller treats NULL as skip (line 353).

**Tried.**  nothing; trivial.

**Open.**  nothing

## `fws_range_fully_set`

- hash: 29b35d631b
- status: draft
- report: func-write-summary-misses-reads-and-rewrites.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 only if every byte of [offset, offset+size) is marked must-write in ps.

**Needs.**
1. Range inside the bitmap: offset >= 0, size > 0, no overflow past FWS_MAX_BYTES.
2. Each byte tested individually.
3. The bitmap itself only holds bytes the callee really writes first (a fact computed elsewhere).

**Checked by.**  1: line 71. 2: lines 73-77. 3: NOTHING in this function; the producer tcc_ir_compute_func_write_summary does not ensure it.

**Tried.**  Program out/a.c (judged: hit): `void setp(int*p,int*o,int s){p=o;*p=7;}` makes bytes 0..3 of param 0 "must write"; the caller's `a[0]=5` is deleted at -O1/-O2/-Os, output 60 instead of 65. Fault is in the producer's flow-insensitive pointer mapping, known as the "other(p,q)" case of func-write-summary-misses-reads-and-rewrites.md.

**Open.**  Offset+size overflow impossible with int range checks as callers pass small values.

## `fws_btype_bytes`

- hash: 1fabef0d16
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Byte size of an int/float btype (1, 2, 4, 8), 0 for anything else.

**Needs.**  The answer for a store must not be larger than the bytes really written; 0 must be treated as unknown by callers.

**Checked by.**  Table lines 86-97. Store scan (line 311) skips size 0; the read scan substitutes 4 (line 291) which is narrower than a struct/8-byte-unknown read, so a read of unknown btype could undercount bytes (read_first), but that is a caller question; dead_init_via_call uses 8 for unknown.

**Tried.**  Run in a.c/b.c only for the INT32 case; no program for the read-size-4 default (struct-typed lval read has btype STRUCT, but a struct copy is not a LOAD of lval with that btype in the cases I know).

**Open.**  Read-first size 4 for non-scalar btypes (struct, INT64 handled) is not pinned by a test.
