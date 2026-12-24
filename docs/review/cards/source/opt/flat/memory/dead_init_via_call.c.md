# source/opt/flat/memory/dead_init_via_call.c

## `tcc_ir_opt_dead_init_via_call`

- hash: a15c9577ae
- status: draft
- report: dead-init-via-call-ignores-asm-goto-exit.md, dead-init-via-call-ignores-indexed-read.md, func-write-summary-misses-reads-and-rewrites.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: rewrites

**Says.**  NOPs a stack-slot STORE before a direct call when the callee's write summary says the call overwrites all of its bytes, and returns the count.

**Needs.**
1. The code that runs at the call is the body that was summarised (not weak or replaced; the Sym still names that function).
2. The summary is true: those bytes are written before any read, on every run of the callee.
3. The summary's parameter index and the call's argument index name the same pointer.
4. The argument is the address of the same stack object the store writes, at the computed offset.
5. The store's whole width lies in the written bytes.
6. Every path from the store reaches the call (no exit by jump, switch, computed goto, asm goto).
7. The call is not reached from elsewhere in a way that needs the store (join between store and call).
8. Nothing between the store and the call reads the bytes: operands, address uses, pointer loads, asm, fourth operands.
9. The store is not volatile.
10. setjmp or a nested function between store and call does not observe the slot.

**Checked by.**
1. func_write_summary.c: tcc_ir_compute_func_write_summary (weak at definition); Sym reuse: NOTHING
2. func_write_summary.c: tcc_ir_compute_func_write_summary; does not hold (func-write-summary-misses-reads-and-rewrites.md)
3. NOTHING here (same report, point 4)
4. lines 51-55, 72-74, 79
5. lines 75-81; is_complex is not looked at: NOTHING
6. lines 66-68 for jumps, switch, IJUMP; asm goto: NOTHING (dead-init-via-call-ignores-asm-goto-exit.md)
7. line 62
8. lines 85-107 for lvalue src1/src2 only; address uses: dead-init-via-call-ignores-indexed-read.md; fourth operand, asm memory: NOTHING
9. NOTHING
10. line 67 (setjmp and nested calls are calls and end the scan); __builtin_setjmp-like ops: NOTHING

**Tried.**
- 1: nested functions in two parents (out/symn.c) and block-scope externs after a nested function (out/symr.c): both "missed", no summary was found at the call.
- 3: struct return with two pointer parameters (out/sret.c): same.
- 5: complex float stored into a float pair or union (out/cplx*.c): same; the dumped store (cplx2, cplx4) was split into two float stores.
- 8: `a*b + x[0]` (out/mla.c): same; no MLA at this point in the dump. asm with an "m" input (out/asmm.c): same; the input is an lvalue src1 and counts as a read.
- 9: volatile local array passed through a cast (out/vol.c): output same, but the dump shows this pass deletes the volatile STORE. A real defect against volatile semantics; no output difference, so no report filed.
- 10: not run. Computed goto after a store (out/vla.c): same, IJUMP ends the scan.

**Open.**  Volatile store removal (9) is seen in IR only. asm that reads the slot through a "memory" clobber and a stored pointer was not run. Summaries across a later weak redeclaration were not tried.
