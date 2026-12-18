# source/obj/tccelf_sym.c

## `section_fit`

- hash: ed586b151e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Shrinks a heap section's buffer to data_offset (or frees it when empty), skipping arena-owned, based or empty data.

**Needs.**  1. data is a plain tcc heap block (not arena, not text window with data_bias)
2. data_base == 0, so data_offset is the buffer size
3. nothing holds a pointer into data across the call

**Checked by.**  1. line 261 (arena, `!data`); data_bias is not tested, but only text_section gets a bias and only per_function .text.<name> sections reach it (function.c:1854)
2. line 261 (data_base)
3. function.c: end of function generation, section is complete

**Tried.**  Ran p1.c with -ffunction-sections: the shrink path ran, same. Bias on a per-function section is unreachable by construction; no program found.

**Open.**  Whether a per-function section can ever be text_section itself.

## `section_reserve_exact`

- hash: b598a17eaa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Makes capacity exactly `size` (absolute offset) bytes, zero-filled, from the arena for input relocs or by heap growth.

**Needs.**  1. size >= data_base, else the unsigned subtraction wraps
2. data_bias == 0 (the realloc path ignores the window)
3. sec->data_allocated bytes of old data are valid to copy
4. the arena Section test uses `sec`, i.e. the Section struct is in the arena

**Checked by.**  1. NOTHING (callers tccelf_load.c:644, tccelf_output.c:914 pass sizes of non-based sections)
2. NOTHING; callers are link-time relocs/new sections, never text_section while spilled
3. line 281 / section_grow_data
4. line 284 (checks sec, deliberately, as data is NULL)

**Tried.**  Judge p1.c: heap path ran; arena branch 285-289 not reached by a C program (link-time only). Callers were read, no violating caller found.

**Open.**  Arena branch not exercised; nb_sections-sized relocs in tccelf_output.c:914 not checked for overflow of `rels * sizeof`.

## `section_release`

- hash: 0d11c9647b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees a section's data unless the arena owns it and resets data, data_allocated and data_offset to zero.

**Needs.**  1. data is arena or heap pointer (not biased)
2. data_bias == 0 and data_base unchanged is acceptable
3. no other pointer into data is used afterwards

**Checked by.**  1. line 300
2. NOTHING; callers (tccelf_output.c:651, 670) are GC of collected .text.<name> sections, text window already merged (tccelf_output.c:1722)
3. caller: GC runs after relocation scan of the kept sections

**Tried.**  Judge p1.c ran all 6 lines (GC release path), same. No program found for the bias case.

**Open.**  Release of a section whose aux/hash caches refer to data: not looked at.

## `section_add`

- hash: fdbcdbc77e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reserves `size` bytes aligned to `align` at data_offset, grows if needed, returns the aligned offset.

**Needs.**  1. align is a power of two >= 1
2. offset+size does not overflow
3. capacity is compared in absolute offsets (data_base + data_allocated)
4. NOBITS gets no storage

**Checked by.**  1. NOTHING (callers pass constants/section alignments)
2. NOTHING (sizes come from input files; not wrapped in size_t on 32-bit target)
3. line 314
4. line 314

**Tried.**  Judge p1.c covered 8 of 9 lines; overflow of a huge `size` not tried (needs a >4GB input section; unreachable on target).

**Open.**  Overflow on a 32-bit size_t host-less target.

## `section_ptr_add`

- hash: cf9c64373b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reserves `size` bytes at data_offset and returns a pointer to them.

**Needs.**  1. the pointer is taken after any realloc (it is)
2. data_base subtraction matches section_add

**Checked by.**  1. line 327 after line 326
2. line 327

**Tried.**  none needed

**Open.**  nothing

## `section_prealloc`

- hash: 0bc95141c3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Grows capacity to hold data_offset+size more bytes without moving data_offset.

**Needs.**  1. data_offset+size and data_allocated use the same origin: data_allocated excludes data_base, data_offset includes it
2. data_bias == 0 (section_realloc handles bias though)

**Checked by.**  1. NOTHING for data_base != 0: needed is absolute but compared with data_allocated (relative), so it under-allocates when the compare is false; section_realloc subtracts data_base itself. The later section_add check (314) uses data_base so it grows again: harmless.
2. section_realloc line 232

**Tried.**  Never ran under the judge (no C program reaches it). Over-rather than under-reserve effect: only wasted growth, so not a miscompile. Verified 2026-12-09: section_prealloc has no caller anywhere in source/ (dead code), so no program can run it.

**Open.**  unreachable: dead code, no caller in source/, lib/ or include/ (rework 2026-12-10: grep -w section_prealloc finds only its declaration, source/include/tcc.h:4670, and its definition, source/obj/tccelf_sym.c:332). Not examined: callers' data_base, there are none.

## `section_reserve`

- hash: 1ffe054069
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Ensures capacity for `size` bytes from the section start and raises data_offset to at least size.

**Needs.**  1. data_base == 0 (compares absolute size to relative data_allocated)
2. data_bias == 0

**Checked by.**  1. caller: tccelf_layout.c:36 passes s1->got, never based
2. caller: got never biased

**Tried.**  Not reached by the judge; only .got is reserved. Its only caller is fill_got_entry (tccelf_layout.c:36), called only from fill_got (tccelf_layout.c:63-68), which runs only for a static link (tccelf_output.c:1600-1601: `file_type == TCC_OUTPUT_EXE && s1->static_link`). The switch's R_X86_64_GOT32/PLT32/GOTPCREL/GOTPCRELX/REX_GOTPCRELX numbers (3, 4, 9, 41, 42) are on an ARM link R_ARM_REL32/LDR_PC_G0/SBREL32/TARGET2/PREL31, so ARM would get there with a REL32 against a symbol that has a GOT slot. Rework 2026-12-10: out/p2.c (`// flags: -fpic`, `#pragma comment(option, "-static")`, a static function defined by asm as an absolute symbol, so its address is an R_ARM_REL32 literal): judged same, section_reserve did not run (the harness compiles with -c and links the objects, so the pragma's -static never reaches tcc's link). By hand, armv8m-tcc -fpic -static -nostdlib -Wl,-oformat=elf32-littlearm under gdb: fill_got runs, but build_got_entries gives the REL32's absolute local symbol no GOT slot (put_got_entry never called), so fill_got_entry returns at `0 == offset`. On x86_64-tcc a static link cannot be built on the judge's host (no libc.a: "library 'c' not found").

**Open.**  unreachable: only fill_got calls it (via fill_got_entry), and fill_got needs a static executable link (tccelf_output.c:1600): the judge's ARM build links the objects without -static (its // flags take only -g/-f/-D/-W, and a pragma's -static stays in the compile step), and x86_64-tcc cannot link -static on the host (no libc.a). Even with -static by hand, no ARM program found gives a REL32-type relocation's symbol a GOT slot.

## `have_section`

- hash: 7176b18c65
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the lowest-numbered live section called `name` from the open-addressed name hash, or NULL.

**Needs.**  1. table never full (probing terminates)
2. every section is inserted under its current name
3. renamed sections are not looked up under the old name

**Checked by.**  1. section_ht_insert line 65 keeps load <= 1/2
2. new_section_at line 181 (private sections are skipped on purpose)
3. NOTHING; sections are not renamed

**Tried.**  Judge p1.c: all but the empty-table line ran.

**Open.**  Name change of an existing section by other code not grepped.

## `find_section`

- hash: e97c5e6365
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the section named `name` or creates it as PROGBITS/ALLOC with pointer alignment.

**Needs.**  1. have_section sees every live section
2. new_section name length handled by strlen alloc

**Checked by.**  1. have_section
2. line 126

**Tried.**  none needed

**Open.**  nothing

## `put_elf_str`

- hash: 733b86aee9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends `sym` (or "") with NUL to section s and returns its offset.

**Needs.**  1. offset fits int
2. sym may alias s->data (memmove, but section_ptr_add realloc may free it first)

**Checked by.**  1. NOTHING (string tables are small)
2. NOTHING in this function; elfsym.c:488 copies from `old`, a separate buffer, per its comment

**Tried.**  Judge p1.c ran it; aliasing caller elfsym.c is the only suspect and copies from a detached buffer.

**Open.**  Other callers passing a pointer into the same strtab not enumerated.

## `elf_hash`

- hash: 1dce2a3b8a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  SysV ELF hash of a NUL string.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  

**Open.**  none

## `rebuild_hash`

- hash: f304ea1646
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Rebuilds the bucket and chain arrays and hash-value cache of symtab s with nb_buckets buckets (0 = keep).

**Needs.**  1. nb_syms >= 1 so hcache[0] is valid
2. nb_buckets > 0 (modulus)
3. hash data_offset reset, then section_ptr_add sized (2+nb+nb_syms) ints, matching the (nb+1)-int zero memset plus nb_syms-1 chain entries
4. strtab (s->link->data) is not moved while looping

**Checked by.**  1. NOTHING; symtab always holds the null symbol (tccelf_sym.c:191)
2. line 430 reads the old value, caller passes 2*nbuckets
3. line 433-439
4. loop does no allocation after line 444

**Tried.**  Judge p1.c ran 28 of 31 lines. Nothing broke.

**Open.**  Reading hash->data[0] at 430 when data_offset was reset by a prior call: caller order not traced.

## `find_elf_sym_with_hash`

- hash: 40d3ac6543
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the index of the symbol named `name` in s via bucket chain, or 0.

**Needs.**  1. s->hash->data has nbuckets > 0
2. hcache entry for every sym_index is current or hcache absent
3. chain indexes < symbol count

**Checked by.**  1. rebuild/init at tccelf_sym.c:188-196
2. line 528-535 and rebuild_hash maintain it
3. rebuild_hash / put_elf_sym

**Tried.**  Judge p1.c: 14 of 15 lines.

**Open.**  A stale hcache after symbols are renamed in place not examined.

## `find_elf_sym`

- hash: bf1408503a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Hashes name and looks it up in s unless s holds only the null symbol.

**Needs.**  1. s->data_offset <= sizeof(Sym) means no real symbol
2. s non-NULL

**Checked by.**  1. line 600
2. callers: tccelf_ld.c:714 checks s1->dynsym, tcc_dynsym_find uses dynsymtab_section

**Tried.**  none needed

**Open.**  nothing

## `tcc_dynsym_find`

- hash: 91679a4f2d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Looks `name` up in the dynsym table, falling back to the YAFF libs.

**Needs.**  1. dynsymtab_section is non-NULL
2. YAFF resolve interns before returning

**Checked by.**  1. caller: tccelf_sym.c:711 inside a link with dynsymtab_section set
2. tccyaff.c:374 set_elf_sym

**Tried.**  none needed

**Open.**  nothing

## `get_sym_addr`

- hash: 5f393d8a35
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Returns st_value of the named symbol in s1->symtab, or (addr_t)-1 (with an error if err) when it is absent or undefined; optionally prefixes '_'.

**Needs.**  1. s1->symtab exists and has data (find_elf_sym guards the null-symbol-only table).
2. name fits buf[256] when forc && leading_underscore.
3. sym_index 0 or SHN_UNDEF means not found.
4. -1 is not a legitimate symbol value.

**Checked by.**  1. libtcc.c / find_elf_sym: data_offset <= sizeof(Sym) returns 0; line 638 then rejects index 0.
2. pstrcpy at 633 truncates silently (no check); leading_underscore is 0 on ARM Thumb targets, so unreachable there.
3. line 638.
4. NOTHING (tcc_get_symbol maps a symbol at 0xFFFFFFFF to NULL).

**Tried.**  p1.c (relocations, weak, local/global symbols): the not-found path (640-642) and the underscore path did not run; no caller that can reach them on ARM was found.

**Open.**  Truncation of names over 254 chars only with leading_underscore (not ARM). Line 637 forms &data[0] even for sym_index 0, harmless.

## `tcc_get_symbol`

- hash: 92e0ecfe15
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Looks up a decorated symbol via get_sym_addr and returns its value as a pointer, NULL if missing.

**Needs.**  trivial wrapper: relies on get_sym_addr; a symbol at -1 reads as missing.

**Checked by.**  line 651

**Tried.**  none

**Open.**  unreachable: no caller in source/ (dead code for the judge): it is the libtcc API entry (LIBTCCAPI, tccelf_sym.c:648, declared in source/driver/libtcc.h:105); grep over source/ finds no call, only tests/libtcc_test.c:92, tests/abitest.c:58, tests/libtcc_test_mt.c:169 and the unit test tests/unit/arm/armv8m/test_tccelf.c:762. The tcc driver never calls it (the ELF entry uses get_sym_addr directly, tccelf_output.c:78/80, tccyaff.c:1750), so no judged C program reaches it.

## `list_elf_symbols`

- hash: 670b6c5d73
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Calls symbol_cb for every global default-visibility symbol with non-zero st_value.

**Needs.**  1. symtab->link strtab valid.
2. Skips symbols with value 0 (also a legitimate address-0 global, and undefined ones).

**Checked by.**  1. symtab->link set at creation.
2. line 668 by design.

**Tried.**  none

**Open.**  unreachable: its only caller is tcc_list_symbols (tccelf_sym.c:682), itself a libtcc API with no caller in source/ (only tests/unit/arm/armv8m/test_tccelf.c:854/1401 call them). By design: a defined global at address 0 is not listed; a weak global (STB_WEAK) is not listed either - by design as upstream tcc.

## `tcc_list_symbols`

- hash: fa244bf47e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Public wrapper for list_elf_symbols.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  unreachable: libtcc API (LIBTCCAPI, tccelf_sym.c:680, source/driver/libtcc.h:108) with no caller in source/; only tests/unit/arm/armv8m/test_tccelf.c:1401 calls it, so no judged C program reaches it.

## `section_reloc`

- hash: 7775ab0d12
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns s->reloc, creating the REL(A) section named from s->name, linked to symtab and sh_info = s's index, if missing.

**Needs.**  1. buf[256] holds the name (snprintf truncates safely).
2. symtab and s belong to s->s1.
3. s has a section number (not SHF_PRIVATE: sh_num valid).

**Checked by.**  1. snprintf bounds it.
2. callers pass symtab_section.
3. NOTHING: a private section has sh_num 0, giving sh_info 0.

**Tried.**  p1.c ran all 10 lines. Private sections with relocations were not constructed: no C source makes one.

**Open.**  Private sections with relocs.

## `put_elf_reloca`

- hash: a7eca23610
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Appends a relocation (offset, type, symbol, addend) to s's reloc section, after checking the symbol index against symtab.

**Needs.**  1. symbol is in range for symtab unless R_RELATIVE.
2. addend is zero on REL targets.
3. offset is within s.

**Checked by.**  1. lines 939-945: an invalid index silently drops the relocation (no diagnostic) - a latent silent miscompile if a caller passes a bad index, but none found.
2. line 955.
3. NOTHING (callers' duty).

**Tried.**  p1.c: 10 of 12 lines; 944 (drop) and 956 never ran, no valid C program reaches them.

**Open.**  Silent drop at 944 is worth an error; only reachable via an internal bug.

## `put_elf_reloc`

- hash: 8dba3335fe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  put_elf_reloca with addend 0.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `get_sym_attr`

- hash: c401a99453
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the sym_attr slot for index, allocating chunks on demand; without alloc returns chunk 0's slot 0 when the chunk is missing.

**Needs.**  1. index >= 0.
2. with alloc=0 and a missing chunk, sym_attr_chunks[0] exists.
3. realloc'd chunk table is zero-filled.

**Checked by.**  1. NOTHING (callers pass symbol indices).
2. NOTHING at 977 explicitly: relies on the state creation calling get_sym_attr(s,0,1) first.
3. memset at 981.

**Tried.**  p1.c ran all but 977.

**Open.**  If 977 is reached with nb_sym_attr_chunks == 0 it dereferences NULL; not reached in the programs run.

## `update_relocs`

- hash: bf5926e41c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Rewrites the symbol index of every relocation section linked to s through old_to_new_syms (offset by first_sym).

**Needs.**  1. old_to_new_syms covers every index in the relocs of s.
2. Sym index 0 stays 0.
3. Only sections with link == s are patched.

**Checked by.**  1. NOTHING: an index >= nb_syms would read past the array; guaranteed only by put_elf_reloca's range check.
2. line 1004-1005 skips negative; index 0 with first_sym 0 maps via the table, local so 0 -> 0.
3. line 998.

**Tried.**  p1.c ran 11 of 12; 1005 not reached. Out-of-range indices cannot be produced by valid C because put_elf_reloca drops them.

**Open.**  Relocs added to the dynsym path with sym indices of symtab (R_RELATIVE hack) are not range checked.

## `tcc_elf_sort_syms`

- hash: d7edbe6fb1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Stable-partitions s into local symbols first, then the rest, sets sh_info to the local count and renumbers relocs.

**Needs.**  1. old_to_new_syms is set for every symbol (each is local or not).
2. sh_info counts locals (the first non-local index) when the table is non-empty.
3. Relocations reference only indices below nb_syms.
4. nb_syms may be 0 (malloc(0)).

**Checked by.**  1. the two passes at 1031-1054 are complementary.
2. line 1041-1042.
3. put_elf_reloca range check; update_relocs.
4. NOTHING (malloc(0) may return NULL and tcc_malloc may abort).

**Tried.**  p1.c covered all 24 lines; local + global + weak symbols with relocations compiled and ran identically at every level.

**Open.**  Empty symtab (nb_syms 0) not tried.

## `create_gnu_hash`

- hash: ddca1e5e71
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Creates .gnu.hash sized for the defined dynsym symbols and fills the 4-word header.

**Needs.**  1. dynsym and dynsym->hash exist.
2. bloom_size is a power of two large enough (loop 1091).
3. nbuckets >= 1.

**Checked by.**  1. NOTHING: dynsym->hash->link dereferenced unchecked; callers create it first (tccelf_output.c:1449).
2. loop at 1091.
3. 1087.

**Tried.**  p1.c ran 20 of 21 lines (only the bloom growth line missed); the output is not dynamically linked on ARM Thumb so the table is not consumed.

**Open.**  Content filled elsewhere, not examined.

## `elf_gnu_hash`

- hash: a01db61280
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  The DJB hash used for .gnu.hash (h*33 + c over bytes).

**Needs.**  none beyond the types

**Checked by.**  trivial: matches the DT_GNU_HASH spec

**Tried.**  none

**Open.**  nothing

## `section_name_hash`

- hash: b523d692a5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  djb2-xor hash of the name's bytes (unsigned).

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `section_ht_grow`

- hash: 8997694df2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Doubles the open-addressing table (64 initially) and reinserts every entry by its name hash with linear probing.

**Needs.**
1. new table has room for every old entry (new size > old count)
2. section names unchanged since insertion
3. count is not changed (entries only moved)

**Checked by.**
1. section_ht_insert line 65 grows at count*2 >= mask, so count < size/2 and the doubled table has free slots; probe loop at 51 ends.
2. new_section_at strcpy's the name once (146); no other writer of Section.name found (grep).
3. count untouched at 37-60, correct.

**Tried.**  Program out/many.c, many2.c, nosec.c: 300 sections with distinct names forces several grows (64->128->256->512); nosec.c 'same', all lines of grow ran. many.c, many2.c, few.c and one.c are judged `o0` (variables in `.myN` read 0), not a fault of these functions: a writable section the mps2-an505 script does not name is an orphan placed after `.data` in RAM, past `__data_end__`, so the startup copy skips it; arm-none-eabi-ld with the same script puts `.my0` at 0x80000004 = `__data_end__` too (verifier, 2026-12-10), so the hosts (Linux) differ from either toolchain on this target. one.c's `.data.my1` and `.rodata.my2` (matched by the script) read right.

**Open.**  nothing

## `section_ht_insert`

- hash: 51e6f83011
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Adds a section to the table by name hash, growing first when count*2 >= mask.

**Needs.**
1. table exists with mask>=1 before probing
2. a free slot exists so the probe ends
3. count matches the number of occupied slots

**Checked by.**
1. mask 0 gives 0>=0 so grow runs and makes 64 (line 65-66).
2. load factor stays <= 1/2 (65).
3. incremented once per store (71); rebuild resets to 0 (80).

**Tried.**  nosec.c (300 sections) ran every line.

**Open.**  Duplicate names are inserted without check; find returns the first-inserted. Callers (find_section) look first, so only direct new_section duplicates, which tcc's own behaviour already shares.

## `section_ht_rebuild`

- hash: f72c3b897d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Throws the table away and re-inserts s1->sections[1..nb_sections), so only surviving non-private sections stay findable.

**Needs.**
1. s1->sections[0] is the null section, skipped
2. every entry in sections[] is a live section (the caller already compacted the array and set nb_sections)
3. private sections stay out

**Checked by.**
1. loop starts at 1 (81).
2. tccelf_output.c:1087-1088 sets nb_sections = nnew before calling.
3. private ones are in priv_sections only (new_section_at 175).

**Tried.**  Ran in nosec.c (8 of 8 lines); no program made sections freed and then looked up by name.

**Open.**  The caller's frees (coalesce_split_sections) not reviewed here; only that rebuild is called after the compaction.

## `section_ht_find`

- hash: 3d9d169730
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the first section with this name, or NULL, probing linearly until an empty slot.

**Needs.**
1. table never full (probe ends)
2. every live non-private section is in the table, no dead one
3. table is NULL-checked before use

**Checked by.**
1. insert's load factor <= 1/2.
2. insert in new_section_at (181); rebuild after frees; tccelf.c:1340 resets table at teardown.
3. line 89.

**Tried.**  nosec.c (300 sections). Line 90 (NULL table) did not run; trivial.

**Open.**  Section freed elsewhere without a rebuild would leave a dangling pointer; only coalesce path seen.

## `link_arena_alloc`

- hash: 94eb918d23
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Bumps the arena pointer by size rounded up to 8 and returns the zeroed block, or NULL if it does not fit.

**Needs.**
1. no overflow in the rounding
2. used <= size so the unsigned subtraction does not wrap
3. the returned block is 8-aligned
4. arena memory is zeroed

**Checked by.**
1. sizes are sizeof(Section)+strlen(name), small.
2. used only grows by checked amounts (108-111).
3. base from tcc_malloc is aligned and every step is a multiple of 8 (107).
4. memset at 112.

**Tried.**  Link-arena path ran only partly in nosec.c (110-113 not reached, no arena in a -c build); not driven further.

**Open.**  Whether the arena is large enough is tcc_link_arena_prepare's business (new_input_section falls back to malloc when NULL).

## `link_arena_owns`

- hash: c05e2d2352
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when p lies inside [link_arena, link_arena+size).

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `new_section`

- hash: b784e50d96
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Allocates a zeroed Section with room for the name and initializes it with new_section_at.

**Needs.**  none beyond the types (name[1] covers the NUL)

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `section_aux`

- hash: 4702ea5cd7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the section's SectionAux, creating it with tcc_mallocz on first use (the comment mentions the arena; the code does not use it).

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `new_input_section`

- hash: ca4fb21c64
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Takes a Section from the link arena when there is room, otherwise from the heap, and registers it.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `new_section_at`

- hash: 4becac31fd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Fills a fresh Section (name, type, flags, alignment) and registers it in sections[] and the name table, or in priv_sections for SHF_PRIVATE.

**Needs.**
1. sec is zeroed and has room for strlen(name)+1 bytes
2. sh_num equals the index in sections[]
3. private sections are not in the table

**Checked by.**
1. both callers: tcc_mallocz(sizeof(Section)+strlen) (name[1] gives the NUL) and link_arena_alloc (zeroes).
2. sh_num set (179) before dynarray_add.
3. else-branch only (177-182).

**Tried.**  many.c ran 21 of 24 lines; versions of types never used (versym 151-153) not driven. (nosec.c: same, 21 of 24; the `o0` of many.c/one.c is the writable-orphan placement explained under section_ht_grow, not this function.)

**Open.**  Private sections keep sh_num 0 (as upstream tcc); callers set it if needed.

## `init_symtab`

- hash: 0ea2cfac42
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Puts the empty string in the strtab, reserves the null symbol, and builds an empty hash section (buckets + chain) in the symtab's hash.

**Needs.**
1. s->link and s->hash are set
2. section_ptr_add returns stable memory for the memset
3. layout nb_buckets, nb_syms, bucket..., chain matches the reader

**Checked by.**
1. new_symtab sets them (206, 209) before the call (211).
2. ptr from the last section_ptr_add and used before any other add to that section.
3. 193-196 sizes (2+nb+1) ints, zeroed.

**Tried.**  Ran fully in every program (new_symtab runs at start of every compile).

**Open.**  chain array has one entry for the null symbol; later growth is rebuild_hash.

## `new_symtab`

- hash: 4aa0d42acc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Creates the symtab, its strtab and hash section, links them, and initializes the empty table.

**Needs.**
1. the three sections are linked before init_symtab
2. entsizes are set

**Checked by.**
1. 206-210.
2. 204, 208.

**Tried.**  Ran fully at every startup.

**Open.**  nothing

## `section_grow_data`

- hash: c765f07d39
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns a buffer of size bytes holding the old data: realloc for heap data, malloc plus copy when the data is inside the arena.

**Needs.**
1. size >= data_allocated for the memcpy
2. arena data is never freed or realloced
3. the old arena bytes remain valid

**Checked by.**
1. section_realloc computes size by tcc_grow_size(data_allocated, new) so size >= data_allocated, and 0 not for the arena case.
2. branch at 220.
3. arena freed only at teardown.

**Tried.**  Lines 222-224 not reached by the programs (no arena); not driven.

**Open.**  The memcpy of data_allocated for an arena section whose data_allocated is smaller than the arena block is fine.

## `section_realloc`

- hash: 1d5846796c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Grows section data to at least new_size (data_bias window or plain), zeroing the new tail and updating data and data_allocated.

**Needs.**
1. new_size >= data_base (and > bias in the window case)
2. grown size >= data_allocated (memset length)
3. new memory beyond the old is zero
4. sec->data points at the base

**Checked by.**
1. callers (section_add) pass offset1 > data_base+allocated, so new_size-data_base > allocated >= 0.
2. tcc_grow_size(have,...) starts from have so size >= have (246, 236).
3. memset at 238, 248.
4. 239, 249.

**Tried.**  Many programs; large sections (300 sections) grew .symtab and ran lines 244-251; the data_bias window (235-241) was not reached.

**Open.**  Window case when new_size < b would wrap; only text_window_spill reaches it.

## `version_add`

- hash: b112b7c96f
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Emits `.gnu.version` (`SHT_GNU_versym`) and `.gnu.version_r` (`SHT_GNU_verneed`) for dynamic symbols matching versioned shared-library imports and marks their libraries `DT_NEEDED`.

**Needs.**
1. `s1->dynsym` and `s1->dynsym->link` are non-NULL whenever `nb_sym_versions > 0`.
2. Every `verndx = sym_to_version[dllindex]` is in `[-1, nb_sym_versions - 1]`.
3. Only `SHN_UNDEF` symbols (or symbols in `TCC_OUTPUT_EXE`) receive a `Verneed` index (`>= 2`), unversioned symbols get `1` (`VER_NDX_GLOBAL`), and null symbol `0` stays `0` (`VER_NDX_LOCAL`).
4. Every `sv->prev_same_lib` chain in `sym_versions` is strictly decreasing (`prev < i`) with valid `sv->lib` and `sv->version` strings.
5. At least one `sv->out_index > 0` runs in each `do { ... } while` chain entered from the outer loop so `vna` is non-NULL at `vna->vna_next = 0`.
6. The `vn` pointer into `verneed_section->data` is recomputed after `section_ptr_add` calls that may reallocate the buffer.
7. `.gnu.version_r` is emitted and `dt_verneednum` set only when at least one `Verneed` entry was created (`nb_versions > 2`), and `DT_VERSYM` is not emitted without `DT_VERNEED`.
8. `version_add` runs before `DT_NEEDED` emission, `dynstr` size finalization, and `update_gnu_hash`.

**Checked by.**
1. NOTHING: line 696 checks only `if (0 == nb_sym_versions) return;` and never checks `if (!s1->dynsym) return;`. Verified via CLI (`armv8m-tcc ... libv.so -static main.c`) -> segfault (`rc=139`) at line 704 because `tcc_load_dll` set `nb_sym_versions > 0` while `-static` skipped creating `s1->dynsym`.
2. `source/obj/tccelf_ld.c:set_sym_version` (62-73) only records indices created by `set_ver_to_ver` (`< nb_sym_versions`); line 712 guards `dllindex < nb_sym_to_version`.
3. Lines 713-727; `sym_index` starts at `1`, leaving `versym[0] == 0` from `section_ptr_add` zero-init (`|| (s1->output_type & TCC_OUTPUT_EXE)` at line 718 is intentional per comment 714-717).
4. `source/obj/tccelf_ld.c:set_ver_to_ver` (39-55) appends entries with `prev_same_lib < v` and `tcc_strdup` strings.
5. Outer loop iterates downward `i = nb_sym_versions; i-- > 0;` (737), skips `sv->out_index < 1` (743), so the first iteration always hits `sv->out_index > 0` (761), and line 767 sets `sv->out_index = -2` to prevent re-emitting earlier entries.
6. Line 778 recomputes `vn` from `verneed_section->data + vnofs` after the `section_ptr_add` loop.
7. Line 733 guards `nb_versions > 2`; `source/obj/tccelf_layout.c:1071` guards `if (versym_section && verneed_section)` (when `nb_sym_versions > 0` and `nb_versions == 2`, an unused `SHF_ALLOC` `.gnu.version` section is still created at line 698).
8. `source/obj/tccelf_output.c:1463` runs `version_add` before `DT_NEEDED` (1470), `dynstr->sh_size` (1503), and `update_gnu_hash` (1606).

**Tried.**
- `out/t_base.c` (`DIR/judge`, `same`, 5 of 60 lines ran): `mps2-an505` links statically against newlib `.a` archives (`nb_sym_versions == 0`), so `version_add` returns at line 696.

**Open.**
- Single-file `DIR/judge` cannot link versioned `.so` inputs, leaving lines 698-787 unreached under `judge`.
- Verified via CLI in `/tmp/` with an `arm-none-eabi-ld -shared --version-script` `libv.so` + `armv8m-tcc`: dynamic exe and `-shared` links emit valid `.gnu.version` / `.gnu.version_r` (`readelf -V`), whereas `libv.so -static main.c` segfaults (`rc=139`) in `version_add` at line 704 (Condition 1).

## `set_elf_sym`

- hash: 9ce646601a
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Inserts a symbol into ELF symbol table `s` or resolves a conflicting non-local symbol by binding, visibility, and section precedence, diagnosing invalid redefinitions as `'name' defined twice`.

**Needs.**
1. `s`, `s->s1`, `s->link`, and `bss_section` are non-NULL, and `name` is non-NULL for every non-local symbol (`sym_bind != STB_LOCAL`).
2. Identical redefinitions (same value, size, info, other, shndx) return the existing symbol index without error or duplication.
3. Patching an existing `SHN_UNDEF` symbol preserves the stronger binding (`STB_GLOBAL` over `STB_WEAK`) and the most constraining visibility (`STV_INTERNAL` < `STV_HIDDEN` < `STV_PROTECTED` < `STV_DEFAULT`).
4. Merging two `SHN_COMMON` symbols keeps the maximum `st_size` and maximum `st_value` (alignment).
5. Strong definitions in `bss_section->sh_num` are not treated as `SHN_COMMON`: two strong `.bss` or `.bss` + `.data` definitions must diagnose `'name' defined twice`.
6. A second strong definition with `STV_HIDDEN` or `STV_INTERNAL` must diagnose `'name' defined twice` (outside `SHF_DYNSYM` and `ST_ASM_SET`), not be silently ignored.
7. `STB_GLOBAL` overrides `STB_WEAK`, `STB_WEAK` yields to `STB_GLOBAL`/`STB_WEAK`, `SHN_UNDEF` yields to defined symbols, and `ST_ASM_SET` may be overridden.
8. A genuinely new non-local `SHN_UNDEF` in `s1->symtab` sets `s1->new_undef_sym = 1` for `--start-group` rescanning.

**Checked by.**
1. `new_symtab` sets `s->link` and `tccelf_new` creates `bss_section`; non-local callers pass non-NULL `name` (`tccelf_reloc.c:634` uses `STB_LOCAL` when `name == NULL`).
2. Lines 811-813 return `sym_index` when all 5 fields match.
3. NOTHING: line 814 branches on `if (esym->st_shndx != SHN_UNDEF)`, so when `esym` is `SHN_UNDEF` execution enters lines 880-892 and unconditionally writes `esym->st_other = other` and `esym->st_info = ELFW(ST_INFO)(sym_bind, sym_type)`. Verified via CLI (`armv8m-tcc`): (a) linking `u1.o` (strong `extern int undef_fn(void);`) + `u2.o` (`__attribute__((weak)) extern int undef_fn(void);`) downgrades `undef_fn` to `STB_WEAK` and links `rc=0` instead of failing like GNU ld; (b) linking `h1.o` (`__attribute__((visibility("hidden"))) extern int hvar;`) + `h2.o` (`int hvar = 42;`) with `-shared` drops `STV_HIDDEN` and exports `hvar` as `DEFAULT` in `.dynsym` (unlike GCC).
4. NOTHING: line 861 (`else if (shndx == SHN_COMMON || shndx == bss_section->sh_num)`) has an empty body and never updates `esym->st_size` or `esym->st_value`. Verified via CLI (`armv8m-tcc -ccompat -fcommon`): linking `c1.o` (`int arr[1];`) + `c2.o` (`int arr[16];`) keeps `arr` at size `4` instead of GNU ld's `64`.
5. NOTHING: lines 855-864 treat `bss_section->sh_num` identically to `SHN_COMMON`. Verified via CLI (`armv8m-tcc -ccompat -fno-common`): linking `b1.o` (`int x;` in `.bss`) + `b2.o` (`int x = 1;` in `.data`) links with `rc=0` in both orders instead of diagnosing `'x' defined twice` like GCC/GNU ld.
6. NOTHING: line 851 (`else if (sym_vis == STV_HIDDEN || sym_vis == STV_INTERNAL)`) has an empty body and silently ignores the second strong definition. Verified via CLI: linking `d1.o` (`int dvar = 1;`) + `d2.o` (`__attribute__((visibility("hidden"))) int dvar = 2;`) links with `rc=0` instead of diagnosing `'dvar' defined twice` like GCC/GNU ld.
7. Lines 833-850 (`SHN_UNDEF`, `STB_GLOBAL` vs `STB_WEAK`), lines 865-874 (`SHF_DYNSYM`, `ST_ASM_SET`), and line 881 (`tcc_error_noabort`).
8. Lines 897-902 set `s1->new_undef_sym = 1` on `do_def` (upgrading an existing `STB_WEAK` `SHN_UNDEF` to `STB_GLOBAL` via `do_patch` does not set `new_undef_sym`).

**Tried.**
- `out/t_base.c` (`DIR/judge`, `same`, 33 of 47 lines ran): exercises `boot.o` and newlib/libtcc1 archive symbol loading via `set_elf_sym`.

**Open.**
- Single-file `DIR/judge` cannot link multiple `.o` files or `-shared` outputs, so lines `830, 838, 841-843, 847, 851, 855-856, 859-861, 865, 869, 873, 881` were not reached under `judge`.
- Conditions 3, 4, 5, and 6 were all confirmed broken via multi-file `.o` CLI tests (`armv8m-tcc` vs `arm-none-eabi-ld` / `gcc`) in `/tmp/`.

## `update_gnu_hash`

- hash: 3b64d50fe2
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Reorders `s1->dynsym` with `SHN_UNDEF` symbols first and defined symbols bucket-sorted by `.gnu.hash`, fills `.gnu.hash` (bloom filter, buckets, chains), and updates dynamic relocations, `.gnu.version`, and `.hash`.

**Needs.**
1. `s1->dynsym`, `s1->dynsym->link`, `s1->dynsym->hash`, and `gnu_hash` are non-NULL with `nb_syms >= 1` (`sym[0]` is `SHN_UNDEF`).
2. `gnu_hash` header (`nbuckets >= 1`, `bloom_size >= 1` power of two, `bloom_shift < 32`) and allocation match the current defined-symbol count in `s1->dynsym`; on mismatch, the function must stop before writing `bloom`/`buckets`/`chain`.
3. Every symbol `0..nb_syms-1` receives a unique `old_to_new_syms[i]` mapping (`SHN_UNDEF` before all defined symbols).
4. Dynamic relocations (`sr->link == s1->dynsym`), `versym_section` (if non-NULL), and `dynsym->hash` are updated to match the reordered `s1->dynsym`.
5. `s1->dynsym` contains no `STB_LOCAL` defined symbols (so `dynsym->sh_info == 1` remains valid).

**Checked by.**
1. `source/obj/tccelf_output.c:1414,1449,1605` creates `s1->dynsym` (with `.dynstr`, `.hash`) and `gnu_hash` when `!s1->static_link`; `new_symtab` inserts null symbol `0` (`SHN_UNDEF`).
2. `create_gnu_hash` (`tccelf_sym.c:1067-1099`) sets `nbuckets >= 1`, `bloom_size >= 1` power of two, `bloom_shift` 5 or 6. On size mismatch, lines 1157-1158 call `tcc_error_noabort("gnu_hash size incorrect")` and NOTHING returns early, so execution continues and can write past `chain`. (`ld_apply_symbols` runs at `tccelf_output.c:1294` before `create_gnu_hash` at `1449`, so defined counts normally match.)
3. Lines 1137-1146 copy all `SHN_UNDEF` symbols (`sym[0]` at `0`); lines 1164-1201 bucket and emit all `st_shndx != SHN_UNDEF` symbols, set chain terminator bit `|= 1`, and populate `bloom`.
4. Line 1209 calls `update_relocs(s1, dynsym, old_to_new_syms, 0)`; lines 1212-1225 permute `versym_section->data`; lines 1230-1231 call `rebuild_hash(dynsym, ptr[0])`.
5. All `s1->dynsym` callers (`tccelf_layout.c:150,162,172,218,248`, `tccelf_reloc.c:444`) add only `STB_GLOBAL`/`STB_WEAK` entries after symbol `0`; `tccelf_output.c:1416` sets `sh_info = 1`.

**Tried.**
- `out/t_base.c` (`DIR/judge`, `same`, 60 of 67 lines ran): exercises the `versym_section == NULL`, `ndef == 0` path.

**Open.**
- Lines `1158` (`gnu_hash size incorrect`) and `1215, 1219-1223` (`versym_section != NULL`) do not run under single-file `DIR/judge` (`mps2-an505` has no versioned `.so`).
- Verified via CLI in `/tmp/` (`armv8m-tcc -rdynamic` and `-shared` against `libv.so`): defined `.dynsym` symbols (`ndef > 0`) with `versym_section != NULL` emit valid `.gnu.hash` and `.gnu.version` (`readelf -I -V --dyn-syms`).

## `put_elf_sym`

- hash: 76c44fd562
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Appends a symbol to `s`, interns valid printable/UTF-8 names in `s->link`, updates `s->hash` and `hash_val_cache` (rebuilding when > `2 * nbuckets`), and appends non-local `SHN_UNDEF` symtab indices to `undef_sym_list`.

**Needs.**
1. Invalid leading name bytes (`< 0x20`, `0x7f..0xc1`, `> 0xf4`) are clamped to `NULL`, and empty/NULL names use `name_offset = 0`.
2. For `s->hash`, `base = (int *)hs->data` is loaded after `section_ptr_add(hs, sizeof(int))`, non-local symbols link into `base[2 + h]` and either call `rebuild_hash(s, 2 * nbuckets)` or grow and zero-pad `hash_val_cache`.
3. Non-local `SHN_UNDEF` symbols in `ts->symtab` are appended to `ts->undef_sym_list` with doubling growth.

**Checked by.**
1. `source/obj/tccelf_sym.c:482-495`.
2. `source/obj/tccelf_sym.c:503-545`.
3. `source/obj/tccelf_sym.c:548-560`.

**Tried.** `out/hello.c` (`same`, 44 of 46 lines) and `out/test_many_syms.c` (`same`, 1200+ global symbols triggering `rebuild_hash` at line 524, 45 of 46 lines).

**Open.** Defensive invalid-leading-byte guard (line 487) is unreachable from valid C/asm symbol names.
