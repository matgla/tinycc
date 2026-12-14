# A view of a local whose block has ended is accepted

Found while writing `tests/formal/borrow_core.py` (no family covers it yet). No diagnostic in yasc with `-Wall`, -O0 and -O2:

```c
int g1(void);
int g1(void) { char *?v = nullptr; { char x = 1; v = &x; } return use(v); }
int g2(int k);
int g2(int k) { int y = 1; int *v = &y; if (k) { int x = 2; v = &x; } return *v; }
```

`-Wdangling-pointer` here means "the address of a local is stored where it outlives the **function**". A block's locals die
at its end (C11 6.2.4p2), and the compiler relies on it: `tcc_ir_frame_scope_block` lets two blocks share frame bytes, so
the view reads another object's value.

Direction: `v = &x` with `x` of an inner block borrows from `x`; the end of the block kills `x` as a `free` kills an owner,
and a later use of `v` is the existing "is used after ..." error. `tcc_ir_frame_scope_block` has the range for aggregates;
scalars need the scope of their Sym.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: A new scope rule in the yasc borrow checker: assigning andx of an inner-block local borrows from it and the block end kills it; needs the Sym scope of scalars, since tcc_ir_frame_scope_block only has aggregate ranges.)
