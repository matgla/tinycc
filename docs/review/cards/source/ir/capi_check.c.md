# source/ir/capi_check.c

## `tcc_ir_capi_begin`

- hash: d1093af8f4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Turns the -Wyasc-c-api check on for this function only if a yasc C-API call was seen and the warning is enabled and warnings are not off, and clears the source count.

**Needs.**  none beyond the types (trivial; a wrong "off" only loses a diagnostic).

**Checked by.**  trivial

**Tried.**  out/a.c, out/b.c (verification, claude-opus-5-5): same; all 4 lines ran (it runs for every function, lifetime.c:65).

**Open.**  It does not reset capi_calls/capi_nb_calls; relies on tcc_ir_capi_free having run after the previous function (capi_check.c: tcc_ir_capi_check end, lifetime.c:14753).

## `tcc_ir_capi_free`

- hash: ace0bd8820
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the per-call records and resets count and sources.

**Needs.**  none beyond the types (trivial; free(NULL) fine, pointer nulled).

**Checked by.**  trivial

**Tried.**  out/b.c (verification, claude-opus-5-5): same; all 6 lines ran. Its callers are capi_check.c:332/450 (only when capi_on, never in a judge build: -w sets warn_none) and lifetime.c:14753 (a body compiled again); b.c reaches the second through the end-of-unit re-optimisation (a read of a never-written non-const static, global_init_prop.c func_late_reopt).

**Open.**  nothing

## `tcc_ir_capi_copy_call`

- hash: 82f81a85c0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies the capi record of call index FROM to index TO (growing the array, zero-filling the new tail) when the record is non-empty.

**Needs.**  1. from is a valid index into capi_calls, else nothing is read.
2. to >= 0 and the array is large enough after growth (n = to+16 > to).
3. new slots are zeroed so later reads see empty records.
4. A record with ret/out/wr all zero need not be copied (TO is stale-free: a previous record at TO is left, not cleared).

**Checked by.**  1. line 125 (from range, to<0).
2. lines 130-136 (grow to to+16).
3. line 134 memset of the tail only.
4. NOTHING for clearing a stale record at TO when FROM is empty (line 128 returns early); TO is a freshly created helper call index, so slot is zero unless the array was reused; caller lifetime.c: tcc_ir_lt_copy_call.

**Tried.**  Read the code; no program: this is a diagnostics-only path (-Wyasc-c-api), the only consequence of a stale record would be a wrong warning, and creating a helper call slot that already holds a record needs a call index reuse I did not find. Verification (claude-opus-5-5): out/a.c (memmove with a run-time length, redirected to __tcc_memmove, string.c:623) runs it: same, only the entry and the return at 126 (no record at all: capi_nb_calls is 0); 127-137 need a capi record at FROM, i.e. a yasc_c_api-attributed builtin (memmove/bcopy/memcmp helper redirects), not tried.

**Open.**  Lines 127-137 (the record read, the empty-record return, growth, copy) never ran.  Whether call indices can be reused for TO after instruction deletion (a stale record at TO with an empty FROM would give a false warning); not examined. Group: begin/free/copy agree on capi_calls ownership; begin leaves freeing to free.
