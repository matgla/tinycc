# source/backend/arch/x86_64/x86_64-link.c

## `relocate`

- hash: 6bcebb1200
- status: draft
- report: x86-64-pie-relative-reloc-rebases-absolute-symbol.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: reports

**Says.**  Patches one relocated field at `ptr` for its type and, in a PIE or shared output, appends the matching dynamic relocation at `qrel`.

**Needs.**
1. `qrel` has room and never overwrites an entry not yet read.
2. A RELATIVE relocation is emitted only for a target that moves with the image (not absolute, not unresolved weak).
3. A symbolic dynamic `R_X86_64_64` carries the whole addend, including any stored in the field.
4. A dynamic relocation's width matches the field (RELATIVE writes 8 bytes, `32/32S` has 4).
5. A value fits its 32-bit field (PC32, PLT32, 32, 32S, GOT forms).
6. A GOTPCREL result uses the relocation's addend.
7. TLS offsets are measured from the end of the whole TLS block.
8. PC32/PC64 in a shared output against a preemptible symbol stay dynamic.

**Checked by.**
1. `tccelf_reloc.c: prepare_dynamic_rel` counts the entries; `qrel` starts at `sr->data` and gains at most one per `rel`.
2. NOTHING (lines 190-192, 203-206): broken for absolute symbols, see report.
3. NOTHING (line 187 uses `rel->r_addend` only; lines 192, 220, 259 also read the field).
4. NOTHING.
5. Line 234 for PC32/PLT32 only; NOTHING for 32, 32S, GOTPCREL, GOTPC32, GOT32.
6. NOTHING (line 276 hard-codes -4); `x86_64-gen.c: emit_got_load` always passes -4.
7. NOTHING (lines 320, 356, 369 use the end of the symbol's own section).
8. Lines 213-223, 253-262; `prepare_dynamic_rel` turns hidden defined PC32 into PLT32.

**Tried.**
2. Absolute symbol referenced from asm data: o0 (out/m.c). From a C initializer (out/j.c, k.c, l.c): same, tcc emits a symbolic reloc. Hidden weak undefined data and function (out/h.c, i.c): same.
3. Static initializers with offsets, own and imported objects (out/a.c, e.c): same, the offset is in `r_addend`. Local pointer tables with offsets (out/d.c, f.c, g.c with -rdynamic): missed; `const_local_table.c: clt_const_store` and `block_copy_init.c` take only 4-byte symbol stores, so on x86_64 they leave no in-field addend.
4. Not run: the host linker rejects absolute 32-bit relocations in a PIE, so there is no valid reference program.
5. Not run: needs an image over 2 GB.
6. Not run: no source of another addend found (`x86_64-asm.c` showed no GOTPCREL).
7. Not run: `_Thread_local` is rejected (`btype.c:638`) and no TLS relocation emitter was found.
Also: global and struct member stores with immediates (out/b.c) and inline asm `sym+off(%rip)` before an immediate (out/c.c): judged missed (lines run below the threshold), no difference seen.

**Open.**  The coverage was weak: about 30 of 110 lines ran. Lines 198-210, 215-222, 248-261, 264-271 and 278-372 never ran. Shared-library output (`== TCC_OUTPUT_DLL`) cannot be judged. Line 187 would drop an in-field addend from `initializer.c:1144` (yasc slices, not judgeable on x86_64). The TLS paths look wrong for a `.tdata` symbol when `.tbss` exists (condition 7), reachable only with foreign objects.

## `code_reloc`

- hash: 183187e8c2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Table lookup: 1 for pc-relative/PLT relocs, 0 for absolute/GOT/TLS ones, -1 for any other type.

**Needs.**
1. Every type the linker can see is either listed or an error for the caller on -1.

**Checked by.**
1. source/obj/tccelf_reloc.c: caller takes -1 as unknown reloc; a wrong 'no' (-1) is the safe direction.

**Tried.**  trivial; tls.c and plain.c ran it (same).

**Open.**  Types such as R_X86_64_GOTPCREL64, GOTPLT64, PC8/16 fall to -1: not exercised.

## `gotplt_entry_type`

- hash: f976b2b42c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Table lookup: classifies a reloc type as NO / AUTO / BUILD_GOT_ONLY / ALWAYS GOT-PLT entry, -1 if unknown.

**Needs.**
1. The class matches what relocate() later expects (a GOT slot exists for GOT*/TLS types, a PLT slot for PLT32).
2. Unknown types give -1.

**Checked by.**
1. source/backend/arch/x86_64/x86_64-link.c:71-90 table; consumer source/obj/tccelf_reloc.c build_got_entries.
2. line 93.

**Tried.**  tls.c (GOTTPOFF/TPOFF path) and plain.c (PLT32) judged same.

**Open.**  Line 93 (unknown type) not reached. R_X86_64_GOTPCRELX is listed ALWAYS but R_X86_64_GOTTPOFF is BUILD_GOT_ONLY: intended.

## `create_plt_entry`

- hash: 859e0fb561
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  Appends a 16-byte PLT stub (jmp *got; push reloc index; jmp PLT0), creating PLT0 on first use, and returns the stub's offset.

**Needs.**
1. PLT0 exists at offset 0 before the first stub.
2. The stub's push index is the index of the JUMP_SLOT reloc of this stub: the reloc must already be in plt->reloc (put_elf_reloc before the call), index = count-1.
3. The final jmp rel32 = -(end of stub) reaches PLT0.
4. Layout agrees with relocate_plt (16-byte stride, displacement at +2, got_offset fixed up later).

**Checked by.**
1. line 109-117.
2. source/obj/tccelf_reloc.c:455 is after put_elf_reloc into s_rel (= s1->plt when dynsym is absent is not the case: relofs is 0 then and the push is index -1, but then no lazy binding is used). Line 123 and 132.
3. line 134 (data_offset after the add is the stub end).
4. checked by hand: see relocate_plt.

**Tried.**  plain.c, tls.c: same, all 21 lines run. Hand check of the displacement arithmetic found no error.

**Open.**  The case where the reloc went to got->reloc (STB_LOCAL branch, RELATIVE) while a PLT stub is made: relofs/index would then not match a JUMP_SLOT; not built.

## `relocate_plt`

- hash: 357c21a77a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  After the final addresses are known, fixes up the rip-relative displacements of PLT0 and each stub, and fills the GOT slots with the address of each stub's push for lazy binding.

**Needs.**
1. Displacement of PLT0 push/jmp = GOT+8/+16 minus next instruction address.
2. Stub i jmp displacement = got - (plt+16*i+6) + got_offset.
3. The i-th plt reloc belongs to the i-th stub (x steps by 16).
4. x is held in an int: the plt address must fit in 31 bits, else write64le sign-extends the slot value.

**Checked by.**
1. line 151-153 (checked by hand: correct).
2. line 156 (correct).
3. create_plt_entry makes reloc and stub in pairs; NOTHING enforces it if a reloc is added to plt->reloc without a stub.
4. NOTHING (line 163: int x = sh_addr + 16 + 6, line 166 write64le of an int). Same as upstream tcc; reachable only with a base address >= 0x80000000 (-Wl,-Ttext), which the judge does not allow.

**Tried.**  A dynamic printf/strlen/abs program (plain.c) and a TLS program judged same. The high-address case could not be run: the judge rejects -no-pie and -Wl flags.

**Open.**  Item 4 is a suspected latent bug (sign extension), not proven by a program, so no report.
