# source/opt/flat/memory/small_global_memset_to_store.c

## `tcc_ir_opt_small_global_memset_to_store`

- hash: 1e3de69ada
- status: draft
- report: small-global-memset-result-written-through.md
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  Rewrites a call `memset(&global+off, 0, N)` (or `__aeabi_memset(&global+off, N, 0)`), N = 1, 2 or 4, whose result nobody reads, into one `STORE #0` of the matching width at the call's slot, and NOPs the call's PARAMs.

**Needs.**
1. The callee is the C library's `memset` / `__aeabi_memset`, not a function of this unit with that name.
2. For a `FUNCCALLVAL`, nothing reads the returned pointer: not as src1 or src2, and not as the address of a store (DEST operand of `STORE`, base of `STORE_INDEXED`).
3. The PARAMs found (and the PARAMs turned into NOPs) are those of this call, by call id and index.
4. The fill value is the constant 0 (a nonzero byte, or 256, must not become a zero store).
5. The length is a constant 1, 2 or 4 (matches the store width, no byte past the request).
6. The destination is the address (not the value) of a global symbol plus a non-negative constant offset, so the store hits the same bytes as the memset.
7. The store is naturally aligned for its width at the address the linker/tcc gives the symbol (`str` and `strh` fault unaligned on ARMv8-M Baseline).
8. The PARAM operands removed have no side effects (they are only immediates and a symbol address), so dropping them loses nothing.
9. Later passes see the new STORE as a write to that symbol: a read of the same object through another name (alias) must not be forwarded over it.
10. The STORE sits in the call's slot, so jump targets and order against other instructions stay as they were.

**Checked by.**
1. small_global_memset_to_store.c:35-43 (`ir_opt_helper_table_name` returns NULL for static/inline or locally defined non-`__` names: purity.c `ir_opt_sym_is_library_helper`).
2. PARTLY: lines 46-73 scan src1 and src2 only. A store through the result has it in the DEST operand: not seen. NEW BUG, see report (out/e1.c hit; out/b1.c, out/e2.c `o0`, the pass has no -O gate).
3. small_global_memset_to_store.c:77-81 and 145-153 (call_params.c: `ir_opt_get_call_param_operand`, call ids are unique per call: function.c `next_call_id++`).
4. small_global_memset_to_store.c:87-90.
5. small_global_memset_to_store.c:93-97 and 127-135 (`total_size` equals the width chosen).
6. small_global_memset_to_store.c:100-107.
7. small_global_memset_to_store.c:109-135, by the TYPE's alignment only (and the addend). The variable's own attributes are not read: NOTHING for `int v __attribute__((packed))`, which tcc places at an odd address (init/alloc.c:776). See Open.
8. small_global_memset_to_store.c:87-100 (only IMM32 and a SYMREF operand are accepted before the PARAMs are NOPed).
9. NOTHING in this function. Left to the later passes (known: load-cse-ignores-alias-symbol.md).
10. small_global_memset_to_store.c:154 (`q->op = STORE` on the CALL's own slot; params before it become NOP).

**Tried.**
2. out/a2.c, b1.c, b3.c, e2.c (`*(T*)memset(...) = v`, wrong at -O0 too: `o0`); out/e1.c (`((int*)memset(..))[1] = v`: hit at -O1 up); out/e3.c, e4.c, h1.c (result into a member access, a variable, an empty `asm` operand): same.
3. out/h2.c: `sum3(x, (memset(&g4,0,4),2), (memset(&g5,0,4),3))`, two memsets nested between the PARAMs of another call: same.
4,5. out/f1.c, i1.c, i2.c (with `#pragma comment(option, "-fno-builtin")` so `mem_inline` leaves the calls; sizes 1/2/4, offsets inside structs and arrays, partial overwrite of an int, memset in a loop, reads after it): same. Fill != 0 and length 3 or > 4 were not tried: the guards are plain compares.
6. out/f1.c, i2.c (globals, statics, array elements, struct members): same.
7. out/c1.c, g1.c: packed struct, `typedef int __attribute__((aligned(1)))`, struct with a packed member: all keep the call or put the store where tcc placed the object aligned; same. out/g2.c: see Open.
9. out/h3.c: `a = ga; memset(&al, 0, 4); return a + ga;` with `al` an alias of `ga`: hit, but the fault is `ssa:load_cse` (known: load-cse-ignores-alias-symbol.md); the call used to hide the alias store.

**Open.**
- Reach: the pass sits behind `mem_inline`, which already rewrites every memset of at most 8 or so bytes with an unused result. With default flags this pass sees only calls `mem_inline` declined (a used result), so conditions 4-8 are almost unreachable; I exercised them with `-fno-builtin` set by a pragma, which is a legitimate user flag. out/a1.c, c3.c, c4.c and c1.c were `missed` for that reason (the pass never saw a memset call).
- Condition 7: `char p; int v __attribute__((packed));` is placed at offset 1 by tcc (gcc ignores `packed` on a variable); `memset(&v, 0, 4)` under `-fno-builtin` becomes `str r0, [r3]` to an odd address (out/g2.c, armv8m-tcc -O1 -c, objdump). `sym_is_4_byte_aligned_for_64bit` in arm-thumb-emit.c:1225 does look at `sym->a.packed`; this pass does not. Not judgeable: the judge runs on qemu mps2-an505 (Cortex-M33), which accepts unaligned `str`, so no hit and no report; it faults on Baseline cores. `sym->a.aligned` (a smaller explicit value) was not tried.
- An `__aeabi_memset` call written by the user was not tried (hosts cannot link it); the argument order (lines 83-84) was read only.
- Interplay with the tu_static_writer late-reopt cleanup (comment at line 20) was not examined: no program with a static written only by such a memset and re-optimised was run.
- No lines were left out of review (160 lines in all).
