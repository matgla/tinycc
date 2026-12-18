# `ovr_find_field` misses `-Woverride-init` for anonymous structs/unions and falsely warns on offset-0 fields of an anonymous struct in a union

**Status:** open · **Severity:** wrong diagnostic (missed `-Woverride-init` warning and false `-Woverride-init` warning) · **Found:** 2026-12-16 (review of `ovr_find_field`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`ovr_find_field` passes `ovr_field(p, *cumofs ? NULL : type, c, f)`, using `*cumofs == 0` as a proxy for "field `f` is a direct member of union `type`". This breaks `-Woverride-init` in both directions when anonymous structs or anonymous unions are designated:
1. False negative: when a union contains an anonymous struct and a non-first member (nonzero `*cumofs`) is initialized before another union member (`{ .y = 1, .z = 2 }`), or when a struct contains an anonymous union (`{ .b = 1, .c = 2 }`), `ovr_find_field` passes `NULL` (or the outer struct) to `ovr_field`, so `ovr_union_member` is never called and `-Woverride-init` misses the override.
2. False positive: when a union's anonymous struct has two fields both at offset 0 (e.g. an empty struct followed by an `int`: `{ .e = {}, .x = 1 }`), `*cumofs == 0` for both, so `ovr_find_field` passes the outer union with `f = e` then `f = x`, causing `ovr_union_member` to emit a false `-Woverride-init` warning even though both fields belong to the same anonymous struct.

## Reproducer
False negative (`out/ovr_anon_union.c`, `// diag: -Woverride-init`):
```c
union U1 {
  struct { int x; int y; };
  int z;
};
struct S1 {
  int tag;
  union {
    struct { int a; int b; };
    int c;
  };
};
union U1 u1 = { .y = 1, .z = 2 };
struct S1 s1 = { .b = 1, .c = 2 };
```

| build | output |
|---|---|
| `gcc -Woverride-init -c` | `15: warning: initialized field overwritten [-Woverride-init]` and `19: warning: initialized field overwritten [-Woverride-init]` |
| `clang -Winitializer-overrides -c` | `15: warning: initializer overrides prior initialization...` and `19: warning: initializer overrides prior initialization...` |
| `armv8m-tcc -c -Woverride-init` (`-O0`, `-O1`, `-O2`, `-Os`) | (no warnings) |

False positive (`out/ovr_edge.c`, `// diag: -Woverride-init -Wno-missing-prototypes`):
```c
union U3 {
  struct { struct {} e; int x; };
};
union U3 u3 = { .e = {}, .x = 1 };
```

| build | output |
|---|---|
| `gcc -Woverride-init -c` | (no warnings) |
| `clang -Winitializer-overrides -c` | (no warnings) |
| `armv8m-tcc -c -Woverride-init` (`-O0`, `-O1`, `-O2`, `-Os`) | `ovr_edge.c:14: warning: initializer for 'x' overrides an earlier one: a union keeps only the member initialized last` |

## Root cause
Pass: none (front end).
`source/frontend/gen/init/initializer.c:730-736` (`ovr_find_field`, line 734): `ovr_field(p, *cumofs ? NULL : type, c, f);`. Testing `*cumofs == 0` neither identifies which union `type`/subobject `f` belongs to nor identifies the direct member of that union when `find_field` descends through anonymous structs/unions.
Missing condition: `ovr_field` must be called with each enclosing union `type` along the `find_field` path (at that union's byte offset and with that union's direct member `Sym`), not gated on `*cumofs == 0`.

## Regression lock
none

## Likely fix
Have `find_field` (or a small helper used by `ovr_find_field`) report/step `ovr_field` for each union encountered along the path (passing the direct member `Sym` of that union and its byte offset), or call `ovr_field` at each step of the anonymous struct/union descent instead of using `*cumofs ? NULL : type`.

**Fix complexity:** S
