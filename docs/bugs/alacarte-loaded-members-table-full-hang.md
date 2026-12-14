# Linking an archive that needs more members than its loaded_members table has slots hangs forever

**Status:** open · **Severity:** hang (linker never terminates) · **Found:** 2026-12-10 (Sonnet review of `alacarte_member_seen`; reproduced by hand with armv8m-tcc, NOT through DIR/judge: the judge takes one C program and cannot build an archive) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`create_archive_sym_cache` sizes the dedup set `loaded_members` at `max(256, nsyms/8)` rounded up to a power of two,
and the set is an open-addressing table with no resize and no "full" check. An archive whose members each define one
symbol (libm-like) and a link that pulls in more members than slots fills the table; the next
`alacarte_member_seen` / `alacarte_mark_member` probe never meets a 0 slot and spins.

## Reproducer
`out/ar/repro.sh` (N=300): 300 objects `int fI(void){return I;}`, `ar rcs libm.a`, `main.c` calls f1..f300, then
`armv8m-tcc -fno-pic -mno-sb-relative-got -nostdlib -o out.elf main.o libm.a`.

| N (members pulled) | armv8m-tcc link |
|---|---|
| 200, 256 | finishes: "_start not defined", rc=1 (expected for -nostdlib: the archive was loaded) |
| 257, 300 | hangs: `timeout 20` kills it, rc=124 |

Re-run by the verifier (N=256, 257, 300) with the same results. The link is host-side (the linker loop), so the -O
level of the program does not matter.
(300 symbols: nsyms/8 = 37 < 256, so the table has 256 slots. Any archive with nsyms <= 2048 and more than 256 pulled
members hangs; a bigger one at more than nsyms/8 pulled members.)

## Root cause
source/obj/tccelf_load.c: `alacarte_member_seen` (line 831 `while (loaded_members[idx])`) and `alacarte_mark_member`
(line 845): both probe linearly until an empty slot. Once all slots are non-zero and the offset is not stored, the loop
is infinite. Sizing at create_archive_sym_cache (lines 973-987) assumes few members are loaded, but the bound is the
number of distinct members (up to nsyms), not nsyms/8.
Missing condition: the table must always keep an empty slot, i.e. be sized for the number of distinct member offsets
(or grown / probe-count bounded), instead of nsyms/8 with a floor of 256.

## Regression lock
none

## Likely fix
Size the table to the next power of two >= 2*nsyms (nsyms bounds the member count), or count entries and double the
table (rehash) before it is more than half full; at least bound the probe loop to mask+1 steps.

**Fix complexity:** S
