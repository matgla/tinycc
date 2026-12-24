# Performance findings

Places where tcc's code is correct but slower or larger than gcc's or LLVM's. They are not bugs, so they are not in
[../../bugs/](../../bugs/README.md); most need design work. One file per finding, reproducers in `repro/`. Delete a file in the commit
that closes it. Moved here from `docs/bugs` on 2026-12-24.

## Kernel, tcc against LLVM

[kernel-bottlenecks-2026-10-12.md](kernel-bottlenecks-2026-10-12.md) is the index: method, numbers (1.188x LLVM's instructions after the
2026-10-14 fixes) and the state of each.

- [`access_ok` read variant stays out of line](kernel-uaccess-access-ok-outlined-bool-tail.md)
- [`mem.eql` call boundary](kernel-mem-eql-outlined-generic-equality.md)
- [ROMFS header return copies](kernel-romfs-fileheader-return-copies.md)
- [ROMFS load reader tail](kernel-romfs-load-name-scan-and-reader-tail.md)
- [Path iterator: `get_file_header` registers, `last`](kernel-componentiterator-marshalling-blocks-inlining.md)
- [Dead high halves of 64-bit values](kernel-u64-zero-high-shift.md)
- [ELF validator copy-local round-trip](kernel-validate-reused-copy-local-roundtrip.md) (a fix exists on `fix/validate-copy-local`, needs a memory cap)
- [`kheap_unlock` release path](kernel-noreturn-call-cfg-fallthrough.md)
- [Template replay loops](kernel-template-replay-invariant-spill-reload.md)
- [Wyhash pair repacking](kernel-wyhash-pair-repacking-spills.md)

## yasvi, tcc against gcc -O2 (2026-12-02)

- [`uxtb` after `ldrb` for an inlined `char` parameter](perf-uxtb-after-ldrb-inlined-char-param.md)
- [yasc slice member copies](perf-yasc-slice-member-copies.md)
- [A range test is two compares](perf-range-test-two-compares.md)
- [The bool of an inlined predicate is not threaded](perf-inlined-bool-not-threaded.md)
- [A loop with a call or an inlined search is not rotated](perf-loop-with-call-or-inlined-search-not-rotated.md)

## Other

- [`ssa:gvn` counts a pointee write through a PARAM as a write to its cell](gvn-param-mutated-counts-pointee-writes.md) (missed CSE; small)
- [malloc free-list scan depends on the heap layout](malloc-free-list-scan-heap-base-shift.md) (userspace libc, not the compiler)
