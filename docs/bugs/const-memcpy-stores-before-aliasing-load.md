# const_memcpy_to_dest moves the destination stores of a struct copy above a load that may read the destination

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of `cmd_try_one`) · **Reported by:** claude-sonnet-5-5

## Summary

A constant-filled local struct `b` is copied with `*d = b;`. Before the copy there is a load `x = e->a[0]` from a pointer that may equal `d`.
`cmd_try_one` replaces the copy by wide stores to `d`, but puts them in the slots of the LAST fills (up to 8 of them), which lie before the load.
When `e == d` the load now reads the new value instead of the old one. Wrong code at -O1, -O2 and -Os.

## Reproducer

Program: `out/const_memcpy_hoist.c` (this directory).

```c
struct S{int a[8];};
__attribute__((noinline)) void f(struct S*d, struct S*e, int *out){
  struct S b;
  b.a[0]=11;b.a[1]=12;b.a[2]=13;b.a[3]=14;b.a[4]=15;b.a[5]=16;b.a[6]=17;b.a[7]=18;
  int x = e->a[0];
  int same = (e == &b);   /* the address compare keeps sra and memmove_to_indexed_stores away */
  *d = b;
  *out = x + same;
}
/* main: struct S s={{1,2,3,4,5,6,7,8}}; f(&s,&s,&o); prints o, s.a[0..2] */
```

-O0 and the hosts: `1 11 12 13`. tcc -O1, -O2, -Os: `11 11 12 13`.
Pass: `const_memcpy_to_dest` (`TCC_NO_CONST_MEMCPY=1` makes the program agree). Without the `e == &b` line the same shape is rewritten earlier by `sra`
and the program is correct, but `TCC_DISABLE_PASS=sra,memmove_to_indexed_stores` shows the same wrong output (`out/a1.c`).
Not a known bug in docs/bugs/README.md.

## Root cause

`source/opt/flat/memory/byte_store_merge.c: cmd_try_one`, lines 975-1019 (slot choice) with the region gate at 762-794.
Missing condition: the region [fill_lo, ci] is checked for stores and jumps, but not for LOADs. The descriptors go into the last n_desc slots, and
when n_desc exceeds the instructions after the last load (here 8 descriptors, 4 slots after the load) some stores land before it.

## Regression lock

none.

## Likely fix

Either reject (return 0) when a LOAD / LOAD_INDEXED / other memory read lies in the region between the first chosen slot and `ci` and may alias `D`,
or choose the slots so that none is before such a load (for example only slots after the last load, else bail).

**Fix complexity:** S
