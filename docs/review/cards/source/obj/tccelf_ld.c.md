# source/obj/tccelf_ld.c

## `ld_update_symbol_values`

- hash: 5bfbe0a75a
- status: draft
- report: ld-boundary-names-override-user-definitions.md, const-named-section-writable-reads-zero-bare-metal.md, const-array-named-section-made-writable.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.** Rewrites the values of linker-script symbols (and the script's recorded output-section VMA/LMA) from the
final section layout.

**Needs.**
1. An allocated section at address 0 counts like any other.
2. An output section's address is the lowest address of the allocated inputs placed in it.
3. Only an output section with no inputs is placed after its region's contents.
4. A section placed there honours the alignment its script body asks for (`. = ALIGN(n)`), also in the symbols.
5. A symbol after input statements lies past those inputs, plus any later `. +=` or `ALIGN`.
6. LMAs do not overlap other loaded contents (orphans included), and the startup copy ranges cover all moved bytes.
7. Boundary-name defaults never replace an object's definition or a script assignment.
8. The defaults match what the names mean (no matching section; `.text` also holding rodata).
9. LOADADDR(s) is the address where s's bytes are loaded.

**Checked by.**
1. NOTHING (lines 779, 930, 992 skip `sh_addr == 0`; 954 takes address 0 as "no inputs")
2. 822-831 (except address 0)
3. 954 (wrong test, see 1)
4. NOTHING (962-964 use the unaligned region end and the parse-time offset)
5. 985-1000 covers "past the inputs" only; the later `. +=` / `ALIGN` part: NOTHING
6. NOTHING for orphans (861-898 walk script sections only)
7. 1033 for in-section assignments only; otherwise NOTHING
8. NOTHING
9. 869-898, 1013-1018

**Tried.**
1. out/ls/z.ld (FLASH at 0), linked, not run: `__tbeg` = 0x20000048 instead of 0, `_etext` = 0. Broken; not judged.
4. out/ls/a.ld: `__heap` after `. = ALIGN(256)` = 0x20000048. Broken; not judged. out/align.c, out/align2.c: same
   (the judge's region end was not shown to be unaligned).
5. Nothing run.
6. out/orphan.c: o0, a const array made writable by the front end (report const-named-section-writable-reads-zero-bare-metal.md).
   out/orphanw.c: o0, but GNU ld with this script also leaves a writable orphan past `__data_end__` (test script, not a bug).
7. out/endvar.c (`int end`, script without `end`) and out/usersym2.c: o0 (report ld-boundary-names-override-user-definitions.md).
   out/usersym.c (`int _etext`): `error`, "'_etext' defined twice" from tcc_add_linker_symbols, also without a script;
   `_etext` is a reserved name, not filed.
8. Nothing run.

**Open.** Needs 1 and 4 are real by the linked images but have no judged program, so no report: the judge's script is
fixed (FLASH at 0x10000000). Lines 871-872, 876-877, 880, 903-904, 948, 959, 1012, 1049-1050 never ran under the
judge. AT(lma), scripts without MEMORY, and needs 5, 8 and 9 were not attacked.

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
