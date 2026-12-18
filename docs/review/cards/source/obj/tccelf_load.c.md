# source/obj/tccelf_load.c

## `tcc_load_object_file`

- hash: 13fa5c65c8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: reports

**Says.**  Merges one ET_REL object's sections, symbols and relocations into the link (0, or -1 with an error).

**Needs.**

1. The file is an ELF REL object of the target's class, byte order and machine.
2. Header indices (e_shstrndx, sh_link, sh_info, st_shndx, name offsets) are in range and reads are complete.
3. Each input section goes to an output section of compatible type, at an offset aligned as it asks.
4. A relocation section lands in the reloc section of the section its target went to.
5. Relocations of a discarded duplicate (.gnu.linkonce) are discarded with it.
6. A new reloc section's target has an output section (line 678 dereferences it).
7. Every symbol of a kept section is rebased by that section's offset; a discarded one resolves to the kept definition.
8. Every relocation's symbol index is remapped and its r_offset rebased, exactly once.
9. Relocations left on disk get the same file position, base offset and remap.
10. Private (GC) sections stay private and are folded back later.

**Checked by.**

1. 403, 409.
2. NOTHING, except 749 (relocation symbol index) and 507 (sh_info, lazy path only).
3. 558, 614-616.
4. 542-544, 592-594 and get_merged_section_name (lockstep names).
5. NOTHING: 575 tests only the section's own name, so ".rel.gnu.linkonce.*" is merged and line 739 gives it offset 0.
6. NOTHING: 671 tests the reloc section, not sm_table[sh_info].s.
7. 693-713.
8. 749-767, except for the case in 5.
9. 507-524, 723, 789-790.
10. 529-538; folding is tccelf_output.c: coalesce_split_sections (not reviewed).

**Tried.**

- 3, 4, 7-9: out/rt1.c (libc and libtcc1 members, 64-bit and float helpers), judge "same", 188 of 232 lines.
- 3, 4, 10: out/gc.c (--gc-sections by pragma), judge "same", the same 188 lines, so the pragma probably did not reach the linker.
- 5: out/lo/a.c + b.o from b.c, linked by hand to ELF: `tab = &target[1]` holds 0x14 alone and 0x24 with b.o added
  (target at 0x10 added twice). arm-none-eabi-ld on the same objects keeps &target[1]. CONFIRMED by inspection, not judged.
- 6: out/lo/c.o (copy without relocation), t.o, b.o (copy with one), same link: armv8m-tcc segfaults. Not judged.
- 10: out/ln/l.c, data name over 256 bytes (private_name truncated at 531), ELF output: .data folded, no leftover section.
- 2: not attacked (malformed objects only).

**Open.**

- 5 and 6 are real but have no report file: they need two objects, and the judge takes one .c per program.
  Likely fix (S): mark a reloc section whose target is link_once as link_once too and skip it. YAFF output rejects a
  .gnu.linkonce.d section, so the data case needs ELF or -r output; .gnu.linkonce.t was not tried.
- The code hardly ran under the judge. Never run: linkonce, section type conflict, empty note, invalid relocation.
- gc_sections_aggressive goes to tcc_load_object_file_lazy (not reviewed). -g loading not exercised: out/dbg.c (judge `error`) and
  out/pg.c (rejected: its pragma is not under `#ifdef __TINYC__`) segfault in the compiler on `#pragma comment(option, "-g")`
  (compile step, not this function; reported at verification as tccelf_output__gc_sections/pragma-option-g-crashes-in-tcc-debug-end.md).
  out/g.c is unclean (prints nothing).
- SHT_GROUP (COMDAT) is ignored, and SHN_XINDEX / more than 65279 sections are not handled; neither was tried.

## `name_list_cmp`

- hash: 4dc4ebc81d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  qsort comparator: strcmp of two `char *` elements.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  Trivial. out/v2.c (--ram-text list read from out/names.txt) (verification, claude-opus-5-5) ran it: same.

**Open.**  nothing

## `tcc_name_list_sort`

- hash: 2bb9e4b6a8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sorts the name array with strcmp order, skipping tcc_qsort for count 0.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  Trivial. out/v2.c (--ram-text list read from out/names.txt) (verification, claude-opus-5-5) ran it: same.

**Open.**  nothing

## `tcc_name_list_read`

- hash: 2eae5d963d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Reads a name file (first word of each line, '#' comments) into a sorted heap array of strdup'd names.

**Needs.**  1. A line is at most 255 chars, or longer lines are not mis-split.
2. A name starts in column 0 (leading blanks are not skipped).
3. fclose/sort happen on every path; names==NULL when n==0.
4. *count set on the failure path.

**Checked by.**  1. NOTHING: fgets with line[256] splits a long line; the rest is read as another line, so a comment longer than 255 chars leaks its tail as names and a name over 254 chars becomes two bogus entries (and never matches).
2. NOTHING: '  foo' truncates at column 0 and is dropped silently.
3. lines 60-63.
4. line 48.

**Tried.**  For that condition no program: the effect is where a function section lands under --ram-text/--hot-text, which no host-comparable output shows; the judge cannot make a hit. out/v2.c (--ram-text list read from out/names.txt) (verification, claude-opus-5-5) ran it: same.

**Open.**  Items 1 and 2 are real defects by reading, unconfirmed by a program. Names with embedded spaces are cut at the first blank by design.

## `tcc_name_list_has`

- hash: 70e915afcc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Binary search: is the len-byte prefix `name` equal in full to an entry of the sorted array.

**Needs.**  1. names sorted in strcmp order.
2. strncmp(name,e,len)==0 plus e[len]==0 is exactly equality with the len bytes of name.
3. count>=0; names[mid] non-NULL.
4. lo+hi does not overflow.

**Checked by.**  1. tcc_name_list_sort in tcc_name_list_read; the hot list is re-sorted at tccelf_output.c:934-935 after its edits.
2. lines 72-76: if the entry is shorter than len strncmp already differs at its NUL; if longer, -e[len]<0 moves left, which is right since name is a prefix and sorts first.
3. count 0 gives hi=-1; read returns NULL only with n=0.
4. NOTHING (needs 2^30 names).

**Tried.**  Hand-checked: len 0, entry equal to prefix, entry longer, entry shorter; all give the right branch. out/v2.c (--ram-text list read from out/names.txt) (verification, claude-opus-5-5) ran it: same.

**Open.**  nothing

## `tcc_name_list_has_unnumbered`

- hash: e76268dc73
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  True when the name, or the name with every `__digits` / `__func_digits` group (at the end or before '_') removed, is in the list.

**Needs.**  1. Sorted list (as has).
2. len<256 so buf holds the stripped copy.
3. Reads of name[i+1], name[j] stay inside the NUL-terminated string.
4. Returns 0 when nothing was stripped (the first lookup already failed).
5. Stripping agrees with ram_text_section_name's.

**Checked by.**  1. as has.
2. line 95.
3. i+1<=len reads the NUL; the digit loops stop at NUL.
4. line 119 `o != len`.
5. NOTHING: ram_text_section_name strips only one trailing number, this strips all, so 'fn__func_12__345' is listed as 'fn' for hot-text but not for ram-text.

**Tried.**  Hand-traced '___12', '__1', '__func_x', empty result (o=0, len 0 lookup never matches a non-empty entry). Not run by a judged program (verification, claude-opus-5-5): its callers are --hot-text only (tccelf_output.c:822 hot_text_listed, arm-link.c:763), and --hot-text needs text_and_data_separation, which the judge's -fno-pic turns off (libtcc.c:5053); with --hot-text the list is never read (judged, no line of the group's list functions ran), and adding -mpic-data-is-text-relative to -fno-pic makes even -O0 fail to run (an inconsistent flag set, not reported).

**Open.**  unreachable: callers hot_text_listed (source/obj/tccelf_output.c:822, used from the --hot-text block at 921-925) and hot_text_branch_side (source/backend/arch/arm/arm-link.c:763) run only with text_and_data_separation, set only by the YasOS target default (source/driver/libtcc.c:2711) or -mpic-data-is-text-relative (libtcc.c:5155): the YasOS PIC data model, which the judge refuses by design; its -fno-pic clears it (libtcc.c:5053) and `// flags:` takes no -m option. Item 5: --ram-text and --hot-text list syntax differ for inner functions; maybe intended, no program.

## `ram_text_section_name`

- hash: e47cf764ff
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  For `.text.f` / `.rel.text.f` of a listed function (with or without its trailing `__N`), makes the name `.time_critical.f` (or `.rel.time_critical.f`) and records it for freeing; else NULL.

**Needs.**  1. Only .text. and .rel.text. names get here (and not '..private').
2. Section and its reloc section get the same decision.
3. Buffer len+32 holds '.rel.time_critical.'+fn.
4. Stripped suffix is `__digits` with a non-empty base.
5. Lookup is pointer-compared with last_lookup_name by the caller, so a fresh string must not be mistaken for a cached one.

**Checked by.**  1. line 132 (*fn only read after the strncmp passed).
2. both use the same fn and list; rela is not handled (NOTHING; ARM uses REL only).
3. 19+len<len+32.
4. line 138 (stripped>=3 and two '_').
5. renamed is a new allocation each call, so the compare never matches wrongly.

**Tried.**  Hand-traced 'a__1' (->'a'), '__1' (kept), 'x__func_12__345' (->'x__func_12'). out/v2.c (verification, claude-opus-5-5) ran 14 of 19 lines; no listed name matched (the program's own functions sit in plain .text, only libc objects bring .text.* sections), so lines 141 and 145-148 did not run: same.

**Open.**  Leaks one string per listed section until tcc_delete by design. `.rela.text.` unhandled.

## `full_read`

- hash: a8dbc51b5f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reads until `count` bytes are in, EOF (returns the short count) or an error (returns -1, losing the bytes read).

**Needs.**  1. count-rnum never exceeds ssize_t range.
2. Callers distinguish -1 and short counts.

**Checked by.**  1. loop invariant rnum<count.
2. tcc_object_type and tcc_link_arena_prepare compare the result; load_data and tccelf_ld.c:178 do not (NOTHING).

**Tried.**  Read only; EINTR is not retried (not reachable in the judge). out/v1.c (plain program, linked against libc by the judge) and out/v2.c (same with `#pragma comment(option, "-Wl,--ram-text=.../out/names.txt")`, names.txt: a comment, `f`, `main__1`, `zz`) (verification, claude-opus-5-5) ran it: same.

**Open.**  Callers that ignore the result (load_data, tccelf_ld.c:178 leaves ehdr uninitialised on a short file).

## `load_data`

- hash: fd0bdd57ec
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Allocates `size` bytes and fills them from the file at `file_offset`; never reports a short read or failed lseek.

**Needs.**  1. lseek succeeds and the file has `size` bytes after the offset (else the tail of the tcc_malloc buffer is uninitialised).
2. size+1 / size are not zero-sized for tcc_load_text.

**Checked by.**  1. NOTHING (return of lseek and full_read dropped; callers ldelf/load_object trust the header sizes).
2. NOTHING (tcc_load_text passes lseek's int result: -1 on a pipe gives size 0 and then buf[-1]=0).

**Tried.**  For that condition no program: both need a truncated object or a non-seekable file, which the judge cannot feed to the linker. out/v1.c (plain program, linked against libc by the judge) and out/v2.c (same with `#pragma comment(option, "-Wl,--ram-text=.../out/names.txt")`, names.txt: a comment, `f`, `main__1`, `zz`) (verification, claude-opus-5-5) ran it: same.

**Open.**  Truncated object: uninitialised heap read in callers. Pipe input to tcc_load_text: write at buf[-1]. Same as upstream TinyCC.

## `gc_keeps_input_sections`

- hash: 639b0a8654
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when --gc-sections is on and the output is not -r.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  Trivial. out/v1.c (plain program, linked against libc by the judge) and out/v2.c (same with `#pragma comment(option, "-Wl,--ram-text=.../out/names.txt")`, names.txt: a comment, `f`, `main__1`, `zz`) (verification, claude-opus-5-5) ran it: same.

**Open.**  nothing

## `gc_private_input_section`

- hash: 1651b32050
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Under GC, true for plain .text and .data/.rodata/.bss (and `.data.*` etc.) input sections, also via their .rel./.rela. names, so each object keeps its own section.

**Needs.**  1. Reloc names map to their target name (same answer for section and reloc section).
2. Exact .text only (per-function .text.f goes through get_merged_section_name).
3. No read past the NUL.

**Checked by.**  1. lines 201-207 (+5 for '.rela.', +4 for '.rel.' land on the dot).
2. line 211.
3. name[1], name[2] read only after name[0]=='.'/name[1]=='r'.

**Tried.**  Hand-traced '.rel.text', '.rela.rodata.str', '.rel', '.r'. out/v1.c (plain program, linked against libc by the judge) and out/v2.c (same with `#pragma comment(option, "-Wl,--ram-text=.../out/names.txt")`, names.txt: a comment, `f`, `main__1`, `zz`) (verification, claude-opus-5-5) ran it: same.

**Open.**  Not checked against coalesce_split_sections (other file): which sections it folds.

## `get_merged_section_name`

- hash: 707fc5b7c4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Canonical name for a function/data section (.text.f->.text, .rodata.x->.rodata, .rel.* alike) unless text sections are kept split by GC or --hot-text.

**Needs.**  1. A section and its reloc section fold in lockstep (.text.f / .rel.text.f / .rela.text.f; same for rodata, data).
2. Data names never fold under GC (gc_private_input_section decides first).
3. Same decision for .rel.bss etc.: none needed.

**Checked by.**  1. lines 242-267 pair each; the hot-text/GC flag is the same for text and rel text.
2. caller in load_object (not in group).
3. .bss has no reloc section.

**Tried.**  Compared the 8 reloc patterns against their targets by eye. '.rel.data' (no suffix) is left, which is right. out/v1.c (plain program, linked against libc by the judge) and out/v2.c (same with `#pragma comment(option, "-Wl,--ram-text=.../out/names.txt")`, names.txt: a comment, `f`, `main__1`, `zz`) (verification, claude-opus-5-5) ran it: same.

**Open.**  With --hot-text and -r output, text is kept split and `.rel.text.*` as well: consistent, but the -r writer is not read.

## `tcc_object_type`

- hash: 33b77f9e2a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reads the ELF header and classifies the file as REL, DYN, AR, YAFF or 0.

**Needs.**  1. `h` initialised for the YAFF memcmp even when fewer than 4 bytes were read.
2. A read error (-1) is not taken as a size.
3. Wrong class ELF falls to the archive test only.

**Checked by.**  1. NOTHING: a file shorter than 4 bytes (or an empty one) leaves h as the caller's uninitialised ehdr (libtcc.c:3006, load_object_file:403) and memcmp(h,YAFFMAG,4) reads it; harmless in practice but an uninitialised read (a stale YAFF magic would be taken).
2. -1 compares unequal as size_t, and >=8 is false.
3. line 292.

**Tried.**  For that condition no program: needs an input file shorter than 4 bytes, which the judge cannot pass to the linker. out/v1.c (plain program, linked against libc by the judge) and out/v2.c (same with `#pragma comment(option, "-Wl,--ram-text=.../out/names.txt")`, names.txt: a comment, `f`, `main__1`, `zz`) (verification, claude-opus-5-5) ran it: same.

**Open.**  Item 1: fix would be `size >= 4 &&` before line 301. Not shown with a program.

## `defer_split_text`

- hash: 8a9fa2b05f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a non-empty executable `.text.*` input section of an EXE/DLL link read from a real file or archive, whose bytes may stay on disk until coalesce_split_sections.

**Needs.**  1. Only sections coalesce_split_sections will fold (same output types, same names).
2. The file stays readable and unchanged until then; path is not stdin.
3. s->name has the final name (after ram-text rename, `.time_critical.` is not deferred).

**Checked by.**  1. NOTHING in this file: deferral happens for hot-text without GC too, where coalesce must run (other file).
2. line 317 (path, '-').
3. line 317 strncmp on s->name.

**Tried.**  Read only. out/v1.c (plain program, linked against libc by the judge) and out/v2.c (same with `#pragma comment(option, "-Wl,--ram-text=.../out/names.txt")`, names.txt: a comment, `f`, `main__1`, `zz`) (verification, claude-opus-5-5) ran it: same.

**Open.**  Items 1: coalesce_split_sections in tccelf_output.c not read; DLL output vs coalesce's output-type test not compared.

## `tcc_link_arena_prepare`

- hash: 88804005e8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pre-sizes one malloc'd arena from section headers of the input objects for EXE/DLL links (estimate only).

**Needs.**  1. Header fields from an untrusted file stay in range for the estimate.
2. Estimate is never required to be exact.
3. fd and shdr are released on every path.
4. total does not wrap.

**Checked by.**  1. shdr bounds: line 352 checks sh_info<e_shnum; sh_size is NOT limited to the file size.
2. comment line 325-326.
3. lines 358, 360.
4. NOTHING: corrupt sh_size ~4 GB on a 32-bit host makes total huge and tcc_malloc fail, or wraps.

**Tried.**  For the corrupt-object case no program. out/v1.c (plain program, linked against libc by the judge) and out/v2.c (same with `#pragma comment(option, "-Wl,--ram-text=.../out/names.txt")`, names.txt: a comment, `f`, `main__1`, `zz`) (verification, claude-opus-5-5) ran it: same.

**Open.**  Item 4: robustness only. -l names open a file of that name from the cwd by accident (harmless estimate).

## `get_be`

- hash: d935443e12
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reads n big-endian bytes (n<=8) into an unsigned long long.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  Trivial. out/v1.c (plain program, linked against libc by the judge) and out/v2.c (same with `#pragma comment(option, "-Wl,--ram-text=.../out/names.txt")`, names.txt: a comment, `f`, `main__1`, `zz`) (verification, claude-opus-5-5) ran it: same.

**Open.**  nothing

## `read_ar_header`

- hash: 8eae2ba8ef
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Reads the 60-byte ar member header at `offset`, NUL-terminates the trimmed name (and the size field) in place, and returns 60 on success, 0 at clean EOF, -1 on a short read or a bad `ar_fmag`.

**Needs.**
1. fd is seekable and `offset` is the start of a member header
2. ar_name is space-padded (trailing blanks are trimmed); ar_size is decimal and shorter than 10 digits (the last byte is overwritten by NUL)
3. callers treat the return value as the header length

**Checked by.**
1. NOTHING for lseek: its result is ignored, a failed seek reads at the old position (the caller then sees a bad ar_fmag or a wrong header) (lines 812-817 catch only a wrong magic)
2. line 822 overwrites ar_size[9]: only an archive over 1e9 bytes per member is hit
3. callers `tcc_archive_index_load` (len > 0) and `tcc_load_alacarte` (len <= 0 -> "invalid archive") test it

**Tried.**  lseek failure on a pipe/special file; not run (the files are archives given on the command line). Verifier: out/link1.c (ordinary link against libc/libtcc1) ran 11 of 13 lines, `same`.

**Open.**  Read the control flow: `*e = 0` at e == p+16 writes ar_date[0], which is unused. A name of 16 non-blank chars is fine.

## `alacarte_member_seen`

- hash: 85339ac93c
- status: draft
- report: alacarte-loaded-members-table-full-hang.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 if offset+1 is stored in the open-addressing set, else 0.

**Needs.**
1. mask+1 is a power of two and the table has mask+1 slots.
2. At least one slot is 0 (table never full), else the probe never ends.
3. offset+1 does not wrap to 0 (offset != ULLONG_MAX).

**Checked by.**
1. create_archive_sym_cache lines 973-987 (rounds up to power of two, mask = size-1).
2. NOTHING (size is max(256, nsyms/8), but up to nsyms members can be marked): known report.
3. Offsets are archive file offsets, far below 2^64: caller get_be.

**Tried.**  out/h1.c, out/h2.c (added in verification: any linked program pulls libc members through the archive cache): same, 7 of 8 lines; line 834 (a member already marked) never ran. Condition 2: the open report.

**Open.**  Line 834 (lookup hit) not run by a program.

## `alacarte_mark_member`

- hash: 6b9ccb7bda
- status: draft
- report: alacarte-loaded-members-table-full-hang.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Inserts offset+1 into the set unless already present.

**Needs.**
1. Same table shape as alacarte_member_seen (power-of-two size, mask).
2. A free slot or the key exists, else the probe loops forever (no resize, no full check).
3. Same hash as alacarte_member_seen (it is identical, so lookups find the slot).

**Checked by.**
1. create_archive_sym_cache lines 973-987.
2. NOTHING: known report alacarte-loaded-members-table-full-hang.md.
3. The two hash lines are textually identical.

**Tried.**  out/h1.c, out/h2.c (added in verification): same, 7 of 7 lines. Condition 2: the open report.

**Open.**  Nothing.

## `find_existing_section`

- hash: c35777554c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the section with that name from the section hash table, or NULL.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed. Verifier: out/link1.c ran it.

**Open.**  nothing

## `archive_name_hash`

- hash: 0cb888fd51
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Cheap hash of a name from its length and a few of its characters; any collision is resolved by strcmp in the lookup.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed. Verifier: out/link1.c ran it.

**Open.**  Reads u[len-4..len-1], u[len>>1], u[(3*len)>>2], u[0]; all < len for len >= 4, u[0] only when len > 0.

## `archive_cache_lookup`

- hash: 93d1a8eb10
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Walks the hash chain of `h` and returns the index of the first symbol with that hash and name, or -1.

**Needs.**
1. `h` is archive_name_hash of `name` (same function)
2. buckets and next arrays were built for this cache (create_archive_sym_cache: next[i] and buckets are all -1 or valid)

**Checked by.**
1. all three callers pass archive_name_hash(name, strlen(name)); the cache builder uses the same function (996)
2. create_archive_sym_cache 969-1000: buckets memset to 0xff, next set for every i

**Tried.**  nothing needed: no NOTHING line. Verifier: out/link1.c ran it.

**Open.**  Chain terminates: indices strictly come from earlier inserts.

## `tcc_group_has_satisfiable_undefs`

- hash: afc63fc572
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 when some still-undefined symbol of undef_sym_list is present in any cached archive index, so that a --start-group rescan may bind something; 0 lets the caller skip the rescan.

**Needs.**
1. every undefined symbol is on undef_sym_list (otherwise a satisfiable undef is missed and the rescan is wrongly skipped)
2. a cache exists for each archive that could satisfy it (archives are cached when first scanned via tcc_load_alacarte)
3. a stale 1 only costs a pass; a wrong 0 drops a member

**Checked by.**
1. tccelf_sym.c list maintenance, not read here; this function trusts it
2. archive_cache_lookup over all caches (908-910); archives never scanned have no cache but were not part of the group
3. one-sided: 'yes' is safe

**Tried.**  Not run: needs a group link with an undef that only a later pass can bind. Open. Verifier: out/link1.c ran 12 of 15 lines (`same`).

**Open.**  A 0 answer is the dangerous one; it depends on the list being complete.

## `find_archive_sym_cache`

- hash: b2d7e75630
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the cache whose filename equals `filename`, or NULL.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed. Verifier: out/link1.c ran it.

**Open.**  nothing

## `tcc_archive_index_load`

- hash: a0247bdec3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Loads (once per path) the index member of the archive into an ArchiveSymbolCache; returns 1 if the cache exists or was built, 0 on any failure.

**Needs.**
1. the first member is the symbol index; its size field is a sane non-negative decimal
2. create_archive_sym_cache's reads stay inside `size` bytes (it trusts nsyms from the file)

**Checked by.**
1. line 1018-1019 check ARMAG, the header magic and name; 1021 the entry size
2. NOTHING: strtol result is stored in an int, a size of 0 or < entrysize makes create_archive_sym_cache read nsyms past the malloc'd block (937-945), and a huge nsyms walks off the buffer; corrupt archive only

**Tried.**  cp1.c (rework 2026-12-10; word-aligned struct copies of 16 and 36 bytes: thumb_copy_stub_call arm-thumb-call.c:899 -> tcc_yaff_libtcc1_has tccyaff.c:614 -> yaff_import_set_build -> tccyaff.c:560/571): same, 12 of 14 lines ran (not 1013 the cached return, 1016 open failure). The earlier "YAFF import only" note was wrong: every ELF build with a struct copy reaches it. Condition 2 (damaged archive index) not attacked: the judge cannot supply a damaged libtcc1.a.

**Open.**  Condition 2 is in create_archive_sym_cache (not in the group) and shared with tcc_load_alacarte.

## `tcc_archive_index_has`

- hash: 44cc558792
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns 1 when the already loaded archive `path` indexes a symbol `name`, else 0 (also 0 when the path was never loaded).

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  cp1.c (rework 2026-12-10, struct copies -> tcc_yaff_libtcc1_has tccyaff.c:615): same, 4 of 5 lines ran (not 1033, the path never loaded).

**Open.**  A 0 for a path that was never loaded is not checked against the callers in tccyaff.c.

## `tcc_archive_cache_free`

- hash: 8a585a60b2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees every cache's arrays and the cache array itself.

**Needs.**
1. each pointer is owned and freed once; ar_index and sym_names point into `data`, not separately owned

**Checked by.**
1. fields freed 1044-1050 match the allocations 953-970, 987; a failed create returns before the array grows (938-942), so no half-built entry is freed

**Tried.**  nothing needed: no NOTHING line. Verifier: out/link1.c ran it.

**Open.**  nothing

## `tcc_typesig_add`

- hash: 1263ea158c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends one TypeSig record (4 strdup'd strings, kind, order) to s1->typesigs.

**Needs.**
1. capacity > nb_typesigs when the record is stored

**Checked by.**
1. lines 1291-1292: realloc when nb is 0 or a power of two. From 0 it allocates 16, but at nb == 1 it reallocates to 2 elements (a pointless shrink; the capacity is still >= nb+1 afterwards, 2 for nb 1, then 4, 8, 16...), so the invariant holds

**Tried.**  nothing needed: no NOTHING line. Verifier: out/xtu1.c (`// flags: -Wcross-tu`) ran 11 of 11 lines, `same`.

**Open.**  Looked at 0,1,2,3,4: always capacity nb+1 or more. Only wasteful, no bug.

## `tcc_typesig_load`

- hash: 18f06b60e2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Splits a .tcc.typesig section into 4-string records and adds each with kind != 0 to the typesig list, with the unit string `unit\x1dobj`.

**Needs.**
1. a record's 4 strings are all inside [data, end) (checked by memchr)
2. `unit` buffer holds strlen(f[3]) + olen + 2 (size computed 1327, snprintf 1329)
3. f[2][0] non-NUL (kind) before use (1325)

**Checked by.**
1. 1319-1321 memchr bounded by end - p; a truncated record is dropped
2. 1327-1329
3. 1325-1326

**Tried.**  nothing needed: no NOTHING line. xtu1.c (`// flags: -Wcross-tu`, re-judged 2026-12-10): same, tcc_typesig_add and typesig_cmp ran, tcc_typesig_load did not; tcc_typesig_section stops before line 1357 (no .tcc.typesig section in any linked input).

**Open.**  unreachable: its only caller is tcc_typesig_section (tccelf_load.c:1365), which needs a `.tcc.typesig` section in a loaded object (tccelf_load.c:469, tccelf.c:996), i.e. a tcc `-c -Wcross-tu` object linked later. The judge's build (tests/ir_tests/qemu/mps2-an505/Makefile:250,266: the program lies outside MAKEFILE_DIR, so it stays a .c on the link line) compiles the program straight to the ELF, where typesig.c:358-376 calls tcc_typesig_add directly; boot.S, libtcc1-bm and newlib carry no such section, and a program cannot add an object to the link (`-Wl,` paths and `.incbin` are refused). p == end after a record exits the loop; a record whose first byte is NUL is treated as padding (shift by one byte), which can re-synchronise at a wrong position only for a damaged section.

## `tcc_typesig_section`

- hash: 0fe89ab1f9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Consumes .tcc.taint / .tcc.typesig sections of an object while linking (returns 1) and leaves the rest to the loader (returns 0); with -r (OUTPUT_OBJ) it keeps them.

**Needs.**
1. the section data lies inside the file (sh_offset + sh_size)
2. obj[1100] holds the source path (snprintf and pstrcpy truncate, no overflow)
3. a section that is consumed is not also copied to the output

**Checked by.**
1. NOTHING: load_data (171-179) ignores a short read: truncated object gives uninitialised bytes, which typesig_load/taint_link_add then parse (bytes read are bounded by sh_size, so no OOB, only garbage); a huge sh_size is a huge tcc_malloc; corrupt object only
2. snprintf / pstrcpy with sizeof obj
3. return 1 at 1353/1368 and caller 469 `continue`

**Tried.**  Not run: needs a corrupted object file; the judge cannot make one. Open. Verifier: out/link1.c / xtu1.c ran 4 of 19 lines (the not-a-typesig-section return).

**Open.**  Trusting sh_size is the same as the loader's other sections.

## `typesig_cmp`

- hash: 8663581b88
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  qsort comparator: by name, ties by insertion order.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed. Verifier: out/xtu1.c (-Wcross-tu) ran it, `same`.

**Open.**  order values are non-negative ints: the subtraction cannot overflow.

## `tcc_typesig_free`

- hash: e0ae1a07dd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Frees every typesig's name/sig/loc/unit and the array, resets to empty.

**Needs.**  none beyond the types (fields are malloc'ed or NULL; array valid for nb_typesigs entries). Calling it twice is safe because it resets to NULL/0 (it is called at tccelf_load.c:1715 and from tcc_delete).

**Checked by.**  Lines 1728-1729 make the second call a no-op; tccelf_load.c:1291-1299 grows the array with entries initialised before nb_typesigs++.

**Tried.**  out/h1.c (no typesigs: loop body 1722-1725 skipped) and out/h2.c (`// flags: -Wcross-tu`, records typesigs: 10 of 10 lines), added in verification: same.

**Open.**  Whether a mid-registration error leaves a half-initialised entry (not seen).

## `create_archive_sym_cache`

- hash: a0b23514cc
- status: draft
- report: alacarte-loaded-members-table-full-hang.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Reads the archive's symbol-index member (size bytes) into memory, appends a new ArchiveSymbolCache that points into it (sym_names, hashes, chained hash table, zeroed loaded-members set) and returns it, or NULL on a short read.

**Needs.**
1. size >= entrysize (>= 0), so get_be(data, entrysize) reads only inside data (and tcc_malloc(size) is not 0/negative).
2. nsyms * entrysize + entrysize <= size (no int overflow, offsets table inside data).
3. The name table holds nsyms NUL-terminated strings inside data[size] (strlen/p stay in bounds); data is not NUL-terminated by us.
4. nsyms >= 0 (for entrysize 8, a 64-bit count is truncated to int; negative nsyms makes tcc_malloc size huge, and ar_ht_size loop is skipped).
5. ar_ht_size loop terminates and does not overflow int (nsyms*2 < 2^31).
6. loaded_members has at least one empty slot for every distinct member offset (needs size >= distinct members).
7. Every ar_ht_next[i] is written (loop covers 0..nsyms-1) and buckets are -1.
8. On NULL return nothing leaks / cache count unchanged (data freed; nothing registered yet).
9. Allocation failure handled (tcc_malloc errors out itself).
10. archive_name_hash agrees with the lookup's hash (same function, same len).

**Checked by.**
1. NOTHING (callers: tcc_archive_index_load passes strtol(hdr.ar_size) unchecked, line 1023; tcc_load_alacarte line 1076 passes size from header; no size >= entrysize test).
2. NOTHING (line 945 computes nsyms*entrysize in int/unsigned long long mix with an untrusted nsyms; no comparison with size).
3. NOTHING (line 994 strlen(p) with no end bound; a truncated or malformed index reads past data).
4. NOTHING (line 943 get_be returns unsigned long long assigned to int nsyms without check).
5. NOTHING (line 965 `nsyms * 2` overflows int for nsyms >= 2^30; ar_ht_size <<= 1 can overflow to 0 and loop forever).
6. NOTHING here (line 973-986 sizes by nsyms/8; open report alacarte-loaded-members-table-full-hang.md).
7. line 990-1001 (loop over all nsyms); line 969 memset 0xff for buckets.
8. line 938-941 (frees data, returns before any state change).
9. libtcc.c: tcc_malloc / tcc_realloc (errors out).
10. line 996 is the only hash writer; lookup compares names (comment at 862).

**Tried.**
1-5: reasoned from code only. These need a crafted .a file with a lying header or index; the judge builds C programs and cannot supply a malformed archive to the linker, so I could not run a program. No program written.
- Verifier: out/a1.c (puts/snprintf/malloc/strlen/atoi) runs the function through tcc's own link of the newlib/libtcc1 archives (tcc_load_alacarte): "same", 45 of 48 lines ran (not 940-941, the short read, and 975, an index with at least 2056 symbols). Conditions 1-5 stay untried: well-formed archives only.

**Open.**  Weak: only one well-formed link ran it (out/a1.c). Malformed-archive hardening (conditions 1-5) looks missing: a truncated/lying index gives out-of-bounds strlen/get_be reads, int overflow of nsyms*entrysize and nsyms*2. Needs a hand-made archive to confirm; archives in the link are normally from ar, so the exposure is only to corrupt input. 6 is the open report.

## `tcc_load_alacarte`

- hash: 439d35e259
- status: draft
- report: alacarte-loaded-members-table-full-hang.md, tcc-load-alacarte-pulls-weak-undefs.md
- by: Antigravity, 2026-12-16
- kind: reports

**Says.** Iteratively loads archive members from `fd` that satisfy unresolved symbols in `s1->undef_sym_list`, compacts `s1->undef_sym_list`, and returns 0 on success or -1 on error.

**Needs.**
1. `cache->loaded_members` open-addressing table always retains at least one empty slot (`0`) so `alacarte_member_seen` / `alacarte_mark_member` terminate.
2. Undefined weak symbols (`ELFW(ST_BIND)(sym->st_info) == STB_WEAK`) must NOT cause archive members to be extracted.
3. `symtab_section->data`, `symtab_section->link->data`, and `s1->nb_undef_syms` are re-loaded on every iteration after `tcc_load_object_file` may reallocate or append symbols.
4. `s1->current_archive_offset` and `s1->current_archive_path` are saved on entry and restored on all return paths.

**Checked by.**
1. NOTHING (`create_archive_sym_cache` sizes `loaded_members` at `max(256, nsyms/8)` — open report `alacarte-loaded-members-table-full-hang.md`).
2. NOTHING (`source/obj/tccelf_load.c:1102` checks only `sym->st_shndx != SHN_UNDEF` — new report `tcc-load-alacarte-pulls-weak-undefs.md`).
3. `source/obj/tccelf_load.c:1090-1105`.
4. `source/obj/tccelf_load.c:1066-1068, 1079-1081, 1148-1150`.

**Tried.** `out/hello.c` (`same`, 45 of 54 lines); `out/test_weak_archive.c` (`o0`: hosts print `0\n`, `arm-none-eabi-gcc` does not extract `iprintf` from `libc.a`, `tcc -O0` prints `1\n`).

**Open.** `alacarte-loaded-members-table-full-hang.md` (requires an archive with >256 pulled members, outside single-file `judge`); `tcc-load-alacarte-pulls-weak-undefs.md`; error paths (1079-1082, 1116-1117, 1125) not exercised.

## `tcc_load_archive`

- hash: e459b9d4cf
- status: draft
- report: alacarte-loaded-members-table-full-hang.md
- by: Antigravity, 2026-12-16
- kind: reports

**Says.** Parses an `ar` archive from `fd`, dispatching `/` or `/SYM64/` symbol indices to `tcc_load_alacarte` in `alacarte` mode or loading every `AFF_BINTYPE_REL` member sequentially otherwise.

**Needs.**
1. Archive member headers pass `read_ar_header` and member `size >= 0` so `file_offset` advances monotonically; `current_archive_offset` and `current_archive_path` are restored on every exit.
2. In `alacarte` mode, `/` (4-byte index) or `/SYM64/` (8-byte index) is present before member objects (or else members are skipped).
3. In non-`alacarte` mode (`AFF_WHOLE_ARCHIVE`), every `AFF_BINTYPE_REL` member is loaded via `tcc_load_object_file(s1, fd, file_offset)`.

**Checked by.**
1. `source/obj/tccelf_load.c:1185-1207, 1263` (`read_ar_header` checks `ARFMAG`; NOTHING prevents negative `size` from `strtol`).
2. `source/obj/tccelf_load.c:1210-1247`.
3. `source/obj/tccelf_load.c:1248-1261`.

**Tried.** `out/hello.c` (`same`, 20 of 66 lines via `/` `alacarte` path).

**Open.** `alacarte-loaded-members-table-full-hang.md` (via `tcc_load_alacarte`); `AFF_WHOLE_ARCHIVE`, `/SYM64/`, `do_bench`, and malformed/indexless archive paths require custom `.a` inputs outside single-file `judge`.
