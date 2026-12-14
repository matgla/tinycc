# `__attribute__((vector_size(N)))` after the declarator is ignored on a struct member

**Status:** open · **Severity:** correctness (wrong type and layout) · **Found:** 2026-12-08 (Sonnet review of `struct_member`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A member written `int a __attribute__((vector_size(16)));` stays a plain `int`. The same spelling on a file-scope
variable makes a vector.

## Reproducer
```c
#include <stdio.h>
struct S { int a __attribute__((vector_size(16))); };
int g __attribute__((vector_size(16)));
int main(void){
  printf("%d\n", (int)sizeof(struct S));
  printf("%d\n", (int)sizeof g);
  return 0;
}
```
(`out/vec_member.c`, judge: o0)

| | output |
|---|---|
| gcc, clang | `16 16` |
| tcc -O0 | `4 16` |

## Root cause
Pass: none (front end). `ad->vector_size` is set at source/frontend/gen/decl/attribute.c:823 and consumed at
btype.c:950 (specifiers) and decl.c:2567 (after the declarator, in `decl` only). `struct_member`
(source/frontend/gen/decl/struct.c:1014) never looks at it after `type_decl`.
Missing condition: a post-declarator `vector_size` must rewrite the member's type as decl.c:2567 does.

`out/leak_vec.c` (`int a __attribute__((vector_size(16))), b;`: sizeof s.a, sizeof s.b) prints `4 4`, hosts
`16 4`: the same gap (judge: o0).

Related: mode-attribute-ignored-on-member-and-parameter.md is the same gap for another attribute.

## Regression lock
none

## Likely fix
Move the decl.c:2567 rewrite into a helper and call it after a member's declarator. Do it together with the per-declarator
reset of member attributes, so the vector type does not carry to the next declarator.

**Fix complexity:** S
