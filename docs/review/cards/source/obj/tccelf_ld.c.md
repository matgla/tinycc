# source/obj/tccelf_ld.c

## `ld_update_symbol_values`

- hash: 5bfbe0a75a
- status: draft
- report: ld-heap-start-ignores-align-after-unaligned-ram-end.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-15
- kind: fact

**Says.**  Rewrites the linker-script symbol values (boundary, section-relative, LOADADDR) and the saved LMA/VMA tables of `ld` from the final section layout, placing NOLOAD sections (.heap, .stack) after the last allocated section of their memory region.

**Needs.**
1. A NOLOAD output section starts at an address honouring the script's `. = ALIGN(n)`.
2. Symbols assigned inside an output section get section base + offset, past input patterns already placed.
3. Boundary symbols (`__bss_end__`, `end`, ...) are updated only if the script/inputs do not define them.
4. `__data_end__`/`_end` etc. cover every input section of the class, including padded sizes where the script intends.
5. LMA of each output section follows its region's load counter, alignment, AT/AT> forms.
6. A section with sh_addr == 0 is not mistaken for absent (address 0 regions).
7. Arrays of LD_MAX_OUTPUT_SECTIONS / LD_MAX_MEMORY_REGIONS are indexed only below the counts (`ld_idx`, `mr`, `lma_cur[mr]`).
8. `mr_end` / NOLOAD placement does not use the section with `output_section_addrs[j] == 0` for sections that exist at 0.

**Checked by.**
1. NOTHING (new bug: ld-heap-start-ignores-align-after-unaligned-ram-end.md)
2. 984-1000
3. NOTHING (attacked, not guarded; open report ld-boundary-names-override-user-definitions.md covers it; 1037-1081 assign by name)
4. 799-800, 998 (data_offset) -- only the name-based class symbols
5. 883-897
6. NOTHING (`!s->sh_addr` skip at 779, 930, 992 treats address 0 as absent; not tried, the test script has no region at 0)
7. 826, 839, 881, 960, 974, 1013 (bounds against nb_*); nb_output_sections vs LD_MAX_OUTPUT_SECTIONS: caller/parser
8. NOTHING (954 uses 0 as "no ELF section")

**Tried.**
- heapal.c, heapdbl.c: 12-byte orphan section last in RAM -> `__heap_start__` 4 mod 8 (bug above, o0).
- heap4.c: 4-byte orphan, aligned (same).
- bound.c: data/bss boundaries with aligned sections: bounds hold (same).
- al1.c, al3.c: bss of 4 and 20 bytes: heap aligned, above __bss_end__ (same).
- ctor.c: constructors, aligned data, .data.zz/.bss.zz: correct (same).
- orph.c: orphan code sections called from .text: `error` (branch out of range), known report orphan-code-section-placed-in-ram-out-of-branch-range.md (sort_sections, not this function).
- orphrw.c: orphan rw section: same.
- al2.c, stkal.c: same. o.c, p.c, q.c, h2.c: rejected by the host build (link fails), no verdict.

**Open.**  Conditions 6 and 8 (regions or sections at address 0), 7 (more than LD_MAX_* sections), the AT/AT> LMA paths at 871-880, 903-904 and the lines the judge never ran (948, 959, 1012, 1049-1050) were not exercised. Code mostly ran with one script, the mps2-an505 one. Carried over from the earlier card: a script with FLASH at 0 (old out/ls/z.ld, linked, not run) gave `__tbeg` = 0x20000048 and `_etext` = 0 (needs 6/8, no judged program: the judge's script is fixed); a symbol after a later `. +=` / `ALIGN` past the inputs, LMA overlap with orphans, LOADADDR, scripts without MEMORY, and whether the boundary-name defaults mean what the names say (no matching section, `.text` also holding rodata) were not attacked.

## `set_ver_to_ver`

- hash: a4d680a1d1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Sets LV[I] to the global index of sym-version (LIB,VERSION), growing LV with -1 and appending a new sym_versions entry if absent.

**Needs.**  
1. I >= 0 (callers pass unsigned vd_ndx / vna_other, at most 65535).
2. lib/version are non-NULL (caller line 108-111 and 136 pass non-NULL).
3. prev_same_lib is the last entry of the same lib seen before the match or the end.

**Checked by.**  
1. Halfword source (ElfW Half to int).
2. tccelf_ld.c:108-111 (lib==NULL case handled), :136.
3. lines 39-46 (loop breaks with v at the match; prev_same_lib set before the break, so it points at the match itself when found, but then it is unused).

**Tried.**  Read only: growth is one element at a time (quadratic but correct); realloc size (v+1) ok. Rework 2026-12-10: out/x1.c (x86_64 mode: these six functions are x86_64-only in the reach data, so `review_pipeline.py eval` with only their --func runs x86_64-tcc on the host, linking against the host libc: /usr/lib64/libc.so is a GNU GROUP ldscript naming the versioned /lib64/libc.so.6, and no -T is given): same, 18 of 18 lines.

**Open.**  nothing

## `set_sym_version`

- hash: 54c16c3ed3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Records verndx for dynsym index SYM_INDEX in sym_to_version unless an entry is already set.

**Needs.**  
1. sym_index >= 0.
2. New slots are filled with -1 (memset covers only the new tail).
3. newelems > sym_index.

**Checked by.**  
1. Caller line 257 passes an index from the dynsym loop.
2. line 68.
3. line 66: sym_index*2 > sym_index for sym_index>0; 1 for 0.

**Tried.**  Read only; the memset size is (newelems - nb) elements, correct. Rework 2026-12-10: out/x1.c (x86_64 mode, linked against the versioned host libc.so.6): same, 9 of 9 lines.

**Open.**  nothing

## `ld_inp`

- hash: 3684c59982
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns the pushed-back char if any, else the next byte of the script fd, or CH_EOF at end or on a read error.

**Needs.**  
1. A byte 0xFF must not be taken for EOF: b is a plain char.
2. A read error should not look like a clean end.

**Checked by.**  
1. NOTHING (on the x86 host `char` is signed, so byte 0xFF returns -1 and bytes >=0x80 return negative values; on ARM it is unsigned. The ARM-hosted compiler is fine; effect is a truncated script that still returns 0).
2. NOTHING (read() returning -1 gives CH_EOF, silently truncating the script).

**Tried.**  Judge cannot feed a linker script: the hosts reject `#pragma comment(option, ...)`, so no program could be judged. Not a miscompile of the compiled program in any case. Rework 2026-12-10: out/x1.c (x86_64 mode, the host libc.so GROUP script is parsed): same, 6 of 6 lines.

**Open.**  Whether the compiler is ever built with signed char on a host that parses non-ASCII scripts.

## `ld_add_file`

- hash: a2d4f20665
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Adds an absolute-path file directly (only when no sysroot), otherwise looks its basename up as a library on the library paths.

**Needs.**  
1. filename non-empty.
2. A failed direct add falls back cleanly (no partial state).

**Checked by.**  
1. Callers pass a token from ld_next, or a stored name. An empty name goes to tcc_add_dll with '%s/%s' and just fails.
2. NOTHING beyond tcc_add_file_internal's own behaviour (it can already have printed an error).

**Tried.**  Read only. Rework 2026-12-10: out/x1.c (x86_64 mode, the host libc.so GROUP names absolute paths): same, 3 of 5 lines (454-456, the library-path lookup of a relative name, not reached).

**Open.**  The relative-name branch (lines 454-456, a GROUP entry without a path). tcc_add_file_internal returning nonzero after a partial load; the trailing '/' basename case gives "".

## `tcc_load_ldscript`

- hash: bd7668578b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: reports

**Says.**  Parses a GNU ldscript subset (INPUT/GROUP/OUTPUT_FORMAT/TARGET); returns 0 at EOF, -1 on unknown command or non-name token, or an error code.

**Needs.**  
1. s1->fd and s1->cc are set up for ld_next.
2. Unrecognised command gives failure so the caller reports the file as unrecognised.
3. cmd[64] never overflows.

**Checked by.**  
1. lines 574-575.
2. lines 590, 619 (return -1).
3. ld_next truncates to name_size-1 (line 428).

**Tried.**  Read only; the known report concerns boundary symbols, not parsing. Rework 2026-12-10: out/x1.c (x86_64 mode, the host libc.so: OUTPUT_FORMAT + GROUP with AS_NEEDED): same, 17 of 24 lines (not: 572, 583-586, 603, 609).

**Open.**  INPUT, TARGET and the error returns (583-586, 603, 609) not run. A name containing a NUL byte is accepted as a name character (strchr on the terminator at line 426); not pursued.

## `tcc_load_linker_script`

- hash: 506de9d348
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Opens a -T linker script, parses it into s1->ld_script and adds the standard symbols.

**Needs.**  
1. The file opens.
2. ld_script is allocated and initialised once.
3. fd is closed on every path after open.

**Checked by.**  
1. line 632.
2. lines 638-642.
3. line 645.

**Tried.**  out/b1.c (opus verify): every judged link uses -T linker_script.ld, so any program runs it: same, 11 of 12 lines. The known report (boundary names overriding user symbols) comes from ld_script_add_standard_symbols, not from here.

**Open.**  Behaviour when two -T scripts are loaded: standard symbols are added twice.

## `ld_apply_symbols`

- hash: 1398cf758f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Writes every defined script symbol into symtab and dynsym as an absolute symbol, honouring PROVIDE only for names no input defines.

**Needs.**  
1. A PROVIDE symbol already defined by an input object keeps its value.
2. A plain assignment overrides.
3. Visibility of a symbol that already exists is applied.
4. A symbol defined on the early pass is updated with the final address on the late pass.

**Checked by.**  
1. lines 684-691.
2. lines 696-701.
3. NOTHING: the update branch (696-701) never sets st_other from vis, so a HIDDEN/PROVIDE_HIDDEN symbol that already exists stays default visibility.
4. `applied` flag, line 686/693.

**Tried.**  out/b1.c (opus verify): the judge links every program with -T linker_script.ld, so the script symbols are applied on each run: same, 24 of 25 lines (690, an input-defined PROVIDE, not reached). The visibility omission affects only the symbol table of an existing entry, not generated code.

**Open.**  Whether an input defining the name after the early pass collides with the ABS definition ("defined twice").

## `ld_section_memory_region`

- hash: 7ebe8d06ea
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the memory region index the script gives to input section NAME and sets *origin to its start, else -1.

**Needs.**  
1. ld_script non-NULL.
2. output-section and region indices are in range.

**Checked by.**  
1. line 732.
2. lines 735, 738.

**Tried.**  out/b1.c (opus verify): same, 10 of 13 lines (the judge's script has no region match for the lines 733/736/739 paths).

**Open.**  nothing

## `ld_script_defines_symbol`

- hash: 23873443d6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if the script has a defined symbol of that name, else 0.

**Needs.**  
1. A script without symbols returns 0.

**Checked by.**  
1. line 749.

**Tried.**  out/b1.c (opus verify): same, 7 of 8 lines. A false 0 only makes boundary defaults override (known report).

**Open.**  nothing

## `set_or_update_global_sym`

- hash: 3f4db8029b
- status: draft
- report: link-without-script-boundary-symbols-end-bss-start.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Sets symbol NAME as an absolute symbol with VALUE, or overwrites the value of an already defined one.

**Needs.**  
1. A symbol defined by input or script must not be overwritten (the report's missing condition).
2. Value 0 stays defined.

**Checked by.**  
1. NOTHING: lines 1093-1098 overwrite any defined symbol (link-without-script-boundary-symbols-end-bss-start.md; the -T path of the same kind is ld-boundary-names-override-user-definitions.md, other code).
2. line 1102 uses SHN_ABS.

**Tried.**  Rework 2026-12-10, x86_64 mode (x86_64-tcc on the host links without -T, so ld_export_standard_symbols runs): out/x1.c same, 9 of 9 lines. out/x4.c (`int end = 5;` read back): o0, hosts `5`, tcc -O0/-O1 `1702112768` (Need 1 false: the variable is overwritten by the layout end). out/x3.c (`extern char end[], __bss_start[]`): error at every level, "undefined symbol": the undefined check (bind_exe_dynsyms, tccelf_output.c:1426) runs before this function can define the names. Both in link-without-script-boundary-symbols-end-bss-start.md (new). out/x2.c: error too (references etext/__bss_start; etext tcc never defines, so not a clean reproducer).

**Open.**  nothing

## `ld_add_file_list`

- hash: 6e4574ceab
- status: draft
- report: ldscript-nested-script-clobbers-reader-state.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Parses the parenthesised file list of an INPUT/GROUP/AS_NEEDED command of an ld script, loads each file (-lX mapped to libX.a/.so), and for GROUP rescans the files while a satisfiable undef remains; returns 0 or an error code.

**Needs.**
1. The script's reader state (s1->fd, s1->cc) is still valid after each ld_add_file, which may load a nested script.
2. Every token position is checked (`(`, EOF, `-l` name, filename) and errors free `libs` (lib_parse_error).
3. libname/filename buffers cannot overflow (pstrcpy / snprintf bounded).
4. AS_NEEDED recursion consumes exactly its own `)`, and files loaded inside it take part in the enclosing GROUP rescan.
5. The GROUP rescan loop terminates and only reloads archives (not plain objects, which would clash as duplicates).
6. new_undef_sym is reset only for the outermost call, and is not left stale for the caller.
7. A name directly followed by `,` is split like a separator (the name charset of ld_next contains ',').

**Checked by.**
1. NOTHING
2. 469-473, 478-482, 490-494, 505-509; 558 frees libs
3. 495 pstrcpy, 498/502 snprintf, ld_next 428 bound
4. 512-514 (recursion returns after its `)` is consumed at 483-486); the inner libs are not added to the outer list: NOTHING
5. NOTHING
6. 466-467 (as_needed skips); not reset on error path: NOTHING
7. NOTHING

**Tried.**
1. out/p3.c, p7.c, p8.c: a script that names another script (glibc libm.so, empty script) fails with "unexpected end of file": NEW bug, ldscript-nested-script-clobbers-reader-state.md. Controls p9/p10 (empty list, real DSO) fine.
4. p4.c/p6.c (AS_NEEDED inside GROUP) hit the bug of 1 before reaching the rescan, so unexercised.
5. Reading only: an archive after a plain object in GROUP would re-add the object on rescan (dup symbols); could not build an archive through the judge (C input only), so not run.
6. Same limitation, not run.
7. Not run (blocked by 1 for -l names; reading only).

**Open.**  Lines 540-556 (rescan loop) never ran: the judge takes only .c files and glibc's libm/libc are scripts, which hit the bug of 1. Weak: the code ran only on the parse path (31 of 52 lines). A byte 0xFF in a script reads as EOF (ld_inp returns signed char -1), not examined.

## `store_version`

- hash: de2b950f3e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Walks a shared library's .gnu.version_d and .gnu.version_r tables and records each version index (local_ver) as a global (lib, version) entry via set_ver_to_ver.

**Needs.**
1. Every vd_aux, vd_next, vn_aux, vna_next, vn_next offset stays inside the loaded verdef/verneed section, and each chain ends (next == 0).
2. dynstr + vda_name / vn_file / vna_name is inside dynstr and NUL-terminated.
3. vd_cnt / vn_cnt auxiliary entries exist in the section (the vernaux loop does not run past the section).
4. The first verdef with vd_cnt != 0 names the library; lib is not NULL when set_ver_to_ver is called (strcmp on lib).
5. Version index (vd_ndx, vna_other & 0x7fff) maps to the right entry; hidden-flag handling (0x8000) skips only the intended entries.
6. Caller guarantees nb_versyms == nb_syms, so versym is consistent with the tables.

**Checked by.**
1. NOTHING
2. NOTHING
3. NOTHING
4. line 108 (lib == NULL assigned from the first populated verdef; later entries only use it after that)
5. line 133 (mask test); line 31 (set_ver_to_ver grows the array to i)
6. tccelf_ld.c:239 (caller)

**Tried.**
1. 2. 3. A malformed offset needs a crafted .so. The judge takes only .c files, so I could not feed one. I read the code and found no check.
- Linked a program against the real libc/libm (out/a.c). Judge: same, 22 of 22 lines ran. Only well-formed tables were exercised.

**Open.**  Weak: only well-formed system libraries ran. A truncated or looping version table in a hostile .so (conditions 1-3) would read out of bounds or loop forever. I could not test this and report it as unchecked, not as a confirmed bug. Also not examined: set_ver_to_ver's growth loop, which reallocs once per index (up to 32767 times) and is only slow.

## `tcc_load_dll`

- hash: 74b1e34dda
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Loads an ELF shared library's non-local `.dynsym` symbols and `.gnu.version*` tables into `s1->dynsymtab_section` and registers its `DT_SONAME` (or basename) via `tcc_add_dllref`.

**Needs.**
1. Rejects wrong-endian/wrong-machine DSOs and DSOs without `SHT_DYNAMIC`.
2. `dynstr` is non-NULL before `DT_SONAME` offsets `dynstr + dt->d_un.d_val`, and duplicate loads of the same `soname` are skipped via `tcc_add_dllref`.
3. Hidden versioned symbols (`vsym & 0x8000`) do not satisfy new unversioned links or shadow default (`@@`) metadata in `s1->dynsymtab_section`.
4. `SHN_UNDEF` DSO symbols do not satisfy `bind_exe_dynsyms` or lock a `verneed` version ahead of a later defining DSO.
5. `v.versym` entry count equals `nb_syms` before calling `store_version` and indexing `v.versym[i]`.

**Checked by.**
1. `tcc_load_dll:203-206, 226-227`.
2. `tcc_load_dll:230-237`: NOTHING checks `dynstr != NULL` if `SHT_DYNAMIC` has `DT_SONAME` without `SHT_DYNSYM`.
3. NOTHING: `tcc_load_dll:273-280` calls `set_elf_sym` before checking `(vsym & 0x8000) == 0`.
4. NOTHING: `tcc_load_dll:273-280` passes `SHN_UNDEF` symbols to `set_elf_sym` and `set_sym_version`.
5. `tcc_load_dll:239-242, 278`.

**Tried.**  `out/dyn1.c`..`out/dyn4_empty_data.c` (`59 of 68` lines ran) judged `same`; `readelf` audit of `/lib64/libc.so.6` and `/lib64/libm.so.6` showed no `OBJECT` size mismatch or `libm` `verneed` vs `libc` `verdef` mismatch (`memcpy`/`powf`/`log2f`/`sinh` differ only in `FUNC` vs `IFUNC`).

**Open.**  Crafted DSOs lacking `SHT_DYNSYM`, exposing hidden-only symbols, or with conflicting `verneed`/`verdef` across two DSOs were not tested.

## `ld_next`

- hash: a6f096513e
- status: draft
- report: ldscript-quoted-filename-rejected.md, ldscript-nested-script-clobbers-reader-state.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Lexes the next linker-script token (`LD_TOK_NAME`, `LD_TOK_EOF`, or punctuation char) from `s1->fd`, skipping whitespace and `/* ... */` comments.

**Needs.**
1. Skips whitespace and `/* ... */` comments cleanly up to `CH_EOF`.
2. Scans unquoted path/name tokens and pushes back the terminating character into `s1->cc`.
3. Recognizes double-quoted `"..."` path/filename tokens as `LD_TOK_NAME`.
4. Does not conflate byte `0xff` in `ld_inp` with `CH_EOF` (`-1`), and keeps reader state intact across nested `ld_add_file` script loads.

**Checked by.**
1. `ld_next:336-361`.
2. `ld_next:343-444`.
3. NOTHING: `ld_next:334-451` lacks `case '"':`, so `"` hits `default:` (`448-450`) and `ld_add_file_list:505` errors with `filename expected`.
4. NOTHING: `source/obj/tccelf_ld.c:312-324` (`ld_inp`) returns signed `char b`, and `tcc_load_ldscript` overwrites `s1->fd`/`s1->cc` (`ldscript-nested-script-clobbers-reader-state.md`).

**Tried.**  `out/ld3.c` (`INPUT ( "0empty.ld" )`) and `out/ld4.c` (`INPUT ( "/lib64/libm.so.6" )`) judged `error` under `x86_64-tcc` while GNU `ld.bfd` accepts both (`42`); `out/dyn1.c`..`out/dyn4_empty_data.c` (`26 of 26` lines ran) judged `same`.

**Open.**  `0xff` byte handling in `ld_inp` was not tested.

## `ld_export_standard_symbols`

- hash: 2c0803f9de
- status: draft
- report: link-without-script-boundary-symbols-end-bss-start.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Computes `.text`, `.data`, `.bss`, and overall `SHF_ALLOC` layout bounds and exports/updates standard boundary symbols (`__bss_start*`, `_edata`, `_etext`, `_end`, `end`, `__heap_start__`, ...) as `SHN_ABS` globals.

**Needs.**
1. Only non-empty `SHF_ALLOC` sections contribute to bounds, including `.text.*`/`.data.*`/`.bss.*`.
2. Only boundary names not defined by user code/objects may be set or updated.
3. Referenced boundary names must exist as placeholders before `bind_exe_dynsyms` checks undefined symbols.

**Checked by.**
1. `ld_export_standard_symbols:1122-1156`.
2. NOTHING: `set_or_update_global_sym` (`source/obj/tccelf_ld.c:1087-1103`) overwrites existing non-`SHN_UNDEF` definitions (`link-without-script-boundary-symbols-end-bss-start.md`).
3. NOTHING: `bind_exe_dynsyms` (`source/obj/tccelf_output.c:1426`) runs before `ld_export_standard_symbols` (`1522`), rejecting `end`/`__bss_start` references (`link-without-script-boundary-symbols-end-bss-start.md`).

**Tried.**  `out/dyn2.c` (`36 of 36` lines ran) and `out/dyn4_empty_data.c` (empty `.data`/`.bss`) both judged `same`.

**Open.**  Nothing beyond the open report.
