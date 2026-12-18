# yasc: slices

A slice is a pointer and the number of elements it may reach, carried
together: `[]T`. It follows Zig's slice semantics in yasc's C syntax,
bounds-checked at runtime while keeping the plain C ABI unchanged at the
boundary.

## Syntax

| Write | Meaning |
|---|---|
| `[]T s` | a slice of T (the prefix goes before the type, as `!T`) |
| `[:0]T s` | a slice whose element at `len` is a zero (C strings) |
| `[]char *view argv` | a slice of `char *view` (pointer derivations bind to T, as for `!T`) |
| `[][]int rows` | a slice of slices |
| `s[i]` | the element, an lvalue; `i < s.len` checked |
| `x[a:b]`, `x[a:]`, `x[:b]`, `x[:]` | slicing an array, a slice or (with `b`) a pointer |
| `x[a:b:0]` | slicing to a `[:0]` slice: `x[b]` is checked to be a zero |
| `s.ptr`, `s.len` | the parts, read-only |

`a..b` (Zig) is not possible in C: `0..n` is one preprocessing number.  Go's
`a:b` is unambiguous inside `[]` (a `?:` is parsed whole before the `:` is
looked at).

## Representation and ABI

A 64-bit unsigned value, ptr in the low word, len in the high one, as `!T`
(docs/yasc/errors.md): an argument or a result in r0:r1, a member of 8
bytes aligned 8, no memory and no copy for a slice in a register at -O0.
Regular C sees `unsigned long long`.  The type is an interned node
(`YASC_SLICE_NODE` in Sym.ymod) whose type is T and whose `c` is the
sentinel.

## Checks

- `s[i]`: `i <u len`; slicing: `b <=u len` (array, slice) and `a <=u b`.
  The failing side is `udf #254`, as -fsanitize's trap mode.
- A `[:0]T` holds its zero terminator: `s[i]` is checked `i <=u len` so the
  zero may be read; a store into `s[i]` (`=`, `op=`, `++`, `--`) traps when
  `i == len` and the converted value is non-zero. Writing a zero constant
  costs nothing extra; a non-constant write adds one compare only at `len`.
  No use of a `[:0]` slice strips its terminator: below `len` a zero ends
  the C string early while preserving `len`, and converting to `[]T` does
  not reach `len`.
- `ssa:vrp` tracks two C-string facts (`strnlen`): reading `p[r]` after
  `r = strnlen(p, m)` yields zero when `r != m` (or `r <u m`) held and
  nothing wrote memory since the call (including through an inlined
  function's return slot), so `p[0:r:0]` eliminates the sentinel check;
  and `i + 1 <=u len` for `i <u len` (requiring `strnlen` to be in the
  same function or inlined into it via `always_inline`).
- `x[a:b:0]`: `x[b] == 0`, read once; `b <u len` for an array or a `[]`
  slice, `b <=u len` for a `[:0]` slice (its own zero may end it), nothing
  for a pointer.
- On at every -O, in every yasc file.  The optimizer removes what it proves:
  ssa:vrp's induction-variable rules (counting up to `s.len`, counting down
  from it, `i-- > 0` too), constant indexes, and values the same through copies
  (`s.len` read twice is `s >> 32` twice).

## Conversions

- array of T -> `[]T` (len: the array's length; a string literal: its
  characters, without the zero) and `[:0]T` (literals only).
- `[]T` -> `[]const T`, `[:0]T` -> `[]T`.
- `const []T` is a slice that is not reassigned; its elements stay T.
- A slice with static storage is initialized from an array or a literal: a
  relocated pointer and the length.  Under -share-rodata (YasOS) a const one
  is in .data, as any const object holding an address: 8 bytes of RAM a word
  for `static const [:0]const char kw[]`, 4 for an array of pointers.
- Nothing else: a pointer only by slicing with its end (`p[0:n]`), and a
  slice to nothing but a slice (`.ptr` and `.len` for regular C).
- Arithmetic, comparisons, casts and tests of a slice are errors.

## Ownership

A slice parameter is a `view`: escape analysis counts it among a `view`
result's sources and `borrows(s)` may name it. Slices themselves are
non-owning views (`owned` slices are not supported).

## Restrictions & current limits

- `-Wlifetime` does not track a slice derived from a local stack array out
  of its function (`return local[0:2]` is not diagnosed).
- `for (x : s)` range loops, `owned` slices, slices of VLAs (`v[0:n]`
  works), and bounded C-string helpers such as `cstr(p, max)` are not
  implemented.
- `while (s[i]) i++` over `[:0]` retains its `i <=u len` bounds check
  (`ssa:vrp` does not prove termination at the sentinel).
- `ssa:bounds_iv` does not inspect slices; slice check elimination happens
  in `ssa:vrp` after loop unrolling and IV strength reduction.
