# lib/bcheck.c

## `__bound_init`

- hash: f5a6aaae27
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by qwen4-35b-a3b, 2026-12-07
- kind: fact

**Says.**  Runtime start-up of the hosted `-b` checker: the first call sets up the TLS flag, environment switches, lock and
libc redirections and registers libc's own objects; every call adds a module's static (address, size) pairs to the splay
tree. It returns nothing. This ARM tree does not build it (config.mak `CONFIG_bcheck=no`; Thumb `-b` uses
`lib/bcheck-bm.c`).

**Needs.**
1. One-time setup runs once, however many modules call it.
2. The TLS key and the allocator redirections exist before anything allocates through them.
3. Every libc function the runtime later calls through a `*_redir` pointer was resolved to non-null.
4. The lock is initialised before its first use, and each `WAIT_SEM` has one matching `POST_SEM` on both paths.
5. `p` is null or a list of (address, size) pairs ended by a zero address.
6. Every pair of every module ends up in the tree: no insert is dropped because an earlier node covers its address.
7. The registered libc ranges (ctype tables, errno) have the right start and length.
8. `exec` holds the program name plus ":" without overflow.
9. Checking is off while the function runs, and on return the calling thread's checking state is what it should be.
10. `use_sem` is set whenever the tree can be touched by more than one thread, including a dlopen'ed runtime.

**Checked by.**  From reading only; no line below was seen to run.

1. 953, 957 (not atomic; relies on constructors running one at a time)
2. 964-968 for the key; 986-996 come before the first `splay_insert` at 1084
3. 1005, 1011, 1018, 1025, 1032 for malloc, free, pthread_create, signal, sigaction, fork; NOTHING for `calloc_redir`,
   `realloc_redir`, `memalign_redir` (993, 995, 996)
4. 976, 954/1080, 1122
5. `source/obj/tccelf_reloc.c: tcc_add_bcheck` (terminator), `source/frontend/gen/init/alloc.c` (pairs, near line 1091),
   `lib/bt-exe.c: __bt_init` (null test); 1107
6. `splay_insert` 2203 drops an address inside an existing node; it relies on distinct static objects not overlapping.
   NOTHING in this function.
7. NOTHING beyond the literal sizes at 1084-1103 (384 entries from -128 matches glibc's table layout, from knowledge,
   not run)
8. 1051-1055 (reads at most size-2 bytes into a zeroed buffer)
9. 968, 1123 for the first call; NOTHING on the re-entry path (953-955 skips 968, 1123 still stores 0)
10. 1059-1076 (heuristic from the return address), otherwise set elsewhere (pthread_create wrapper, not reviewed)

**Tried.**  Nothing was tried against any condition: no program can run a line of this function under the judge.
- Why: for `lib/` targets `scripts/review_rtcov.py` builds the file with `arm-none-eabi-gcc`; compiling `lib/bcheck.c`
  that way stops at line 37 (`sys/syscall.h: No such file or directory`, newlib). More programs cannot change this.
- `out/a.c` (no `-b`): "same", no coverage lines. Proves nothing about 1-10.
- `out/b.c` (`-b` by pragma): "error", the compiler segfaulted (see Open). Proves nothing about 1-10.
- 3, 6, 7, 9: not attacked.

**Open.**
- Not verified at all: the code never ran. Needs a hosted Linux build of `bcheck.o` to test, which this tree and the
  judge do not provide.
- Outside this function, found on the way: `out/d.c` (`#pragma comment(option, "-b")` and one global) makes
  `armv8m-tcc -c` segfault; `-b` on the command line does not. Likely cause, from reading only:
  `source/obj/tccelf.c` creates `bounds_section` (line 81) only if `-b` is already set when the state is set up.
  Not a "hit", so no report file.
- 9, suspected from reading only, not a reported bug: a thread that disabled checking with `__bounds_checking(1)` and
  then loads a bounds-checked module has its counter reset to 0 by line 1123, so checking comes back on too early.
- 3: a libc lacking `memalign` would leave a null pointer; whether its users test it was not checked.
- No caller passing `mode > 0` (`-run`) was found by grep; only `__bt_init` with -1.
- The `_WIN32`, `__APPLE__` and BSD branches were not reviewed.
