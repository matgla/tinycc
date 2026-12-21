#include <stdio.h>

typedef void *vp_t;
struct S { int x; };
union U { int i; float f; };

static int ret_long(int x) { void *p = x ? (void *)(long)&&a : (void *)(long)&&b; goto *p; a: return 11; b: return 22; }
static int ret_ptr(int x) { void *p = x ? (void *)&&a : (void *)&&b; goto *p; a: return 33; b: return 44; }
static int ret_typedef(int x) { vp_t p = x ? (vp_t)&&a : (vp_t)&&b; goto *p; a: return 55; b: return 66; }
static int ret_local_typedef(int x) { typedef void *lvp; lvp p = x ? (lvp)&&a : (lvp)&&b; goto *p; a: return 77; b: return 88; }
static int ret_struct_ptr(int x) { void *p = x ? (struct S *)&&a : (struct S *)&&b; goto *p; a: return 99; b: return 111; }
static int ret_union_ptr(int x) { void *p = x ? (union U *)&&a : (union U *)&&b; goto *p; a: return 122; b: return 144; }
static int ret_qual(int x) { void *p = x ? (void * const)&&a : (void * const)&&b; goto *p; a: return 166; b: return 177; }
static int ret_double_paren(int x) { void *p = x ? (((void *)&&a)) : (((void *)&&b)); goto *p; a: return 188; b: return 199; }
static int ret_typeof(int x) { void *p = x ? (__typeof__(void *))&&a : (__typeof__(void *))&&b; goto *p; a: return 211; b: return 222; }
static int ret_array_ptr(int x) { void *p = x ? (int (*)[1])&&a : (int (*)[1])&&b; goto *p; a: return 233; b: return 244; }
static int ret_func_ptr(int x) { void *p = x ? (void (*)(void))&&a : (void (*)(void))&&b; goto *p; a: return 255; b: return 266; }
static int ret_const_ptr(int x) { const void *p = x ? (const void *)&&a : (const void *)&&b; goto *p; a: return 277; b: return 288; }
static int ret_atomic(int x) { void *p = x ? (_Atomic(void *))&&a : (_Atomic(void *))&&b; goto *p; a: return 299; b: return 311; }
static int ret_bitint_inner(int x) { void *p = x ? (void *)(_BitInt(32))&&a : (void *)(_BitInt(32))&&b; goto *p; a: return 322; b: return 333; }
static int ret_attr(int x) { void *p = x ? (void * __attribute__((aligned(4))))&&a : (void * __attribute__((aligned(4))))&&b; goto *p; a: return 344; b: return 355; }
static int ret_ull_inner(int x) { void *p = x ? (void *)(unsigned long long)&&a : (void *)(unsigned long long)&&b; goto *p; a: return 388; b: return 399; }
static int ret_restrict(int x) { void *p = x ? (void * restrict)&&a : (void * restrict)&&b; goto *p; a: return 411; b: return 422; }
static int ret_named_param(int x) { void *p = x ? (void (*)(int q))&&a : (void (*)(int q))&&b; goto *p; a: return 433; b: return 444; }
static int ret_struct_def(int x) { void *p; if (x) p = (struct { int v; } *)&&a; else p = (struct { int v; } *)&&b; goto *p; a: return 455; b: return 466; }
static int ret_enum_def(int x) { void *p; if (x) p = (enum { EA1 = 1, EB1 } *)&&a; else p = (enum { EA2 = 1, EB2 } *)&&b; goto *p; a: return 477; b: return 488; }

static int helper(int x) { return x + 1; }
static int paren_land(int x) { return (x) && 3; }
static int expr_land(int x) { return (x + 1) && 2; }
static int cast_land(int x) { return (int)x && 3; }
static int call_land(int x) { return helper(x) && 3; }

#define W(name) __attribute__((noinline)) static int w_##name##1(void) { return name(1); } \
__attribute__((noinline)) static int w_##name##0(void) { return name(0); }
W(ret_long) W(ret_ptr) W(ret_typedef) W(ret_local_typedef) W(ret_struct_ptr) W(ret_union_ptr)
W(ret_qual) W(ret_double_paren) W(ret_typeof) W(ret_array_ptr) W(ret_func_ptr) W(ret_const_ptr)
W(ret_atomic) W(ret_bitint_inner) W(ret_attr) W(ret_ull_inner) W(ret_restrict) W(ret_named_param)
W(ret_struct_def) W(ret_enum_def) W(paren_land) W(expr_land) W(cast_land) W(call_land)

int main(void)
{
    printf("%d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d\n",
           w_ret_long1(), w_ret_long0(), w_ret_ptr1(), w_ret_ptr0(), w_ret_typedef1(), w_ret_typedef0(),
           w_ret_local_typedef1(), w_ret_local_typedef0(), w_ret_struct_ptr1(), w_ret_struct_ptr0(),
           w_ret_union_ptr1(), w_ret_union_ptr0(), w_ret_qual1(), w_ret_qual0(), w_ret_double_paren1(), w_ret_double_paren0(),
           w_ret_typeof1(), w_ret_typeof0(), w_ret_array_ptr1(), w_ret_array_ptr0(), w_ret_func_ptr1(), w_ret_func_ptr0(),
           w_ret_const_ptr1(), w_ret_const_ptr0(), w_ret_atomic1(), w_ret_atomic0(), w_ret_bitint_inner1(), w_ret_bitint_inner0(),
           w_ret_attr1(), w_ret_attr0(), w_ret_ull_inner1(), w_ret_ull_inner0(),
           w_ret_restrict1(), w_ret_restrict0(), w_ret_named_param1(), w_ret_named_param0(), w_ret_struct_def1(), w_ret_struct_def0(),
           w_ret_enum_def1(), w_ret_enum_def0(),
           w_paren_land1(), w_paren_land0(), w_expr_land1(), w_expr_land0(), w_cast_land1(), w_cast_land0(),
           w_call_land1(), w_call_land0());
    return 0;
}
