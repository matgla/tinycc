#if defined HALF_FETCH_ADD
_Float16 f_half(_Float16 *p, _Float16 v)
{
  return __atomic_fetch_add(p, v, __ATOMIC_SEQ_CST); // expect-error: integral
}
#elif defined BF16_FETCH_ADD
__bf16 f_bf16(__bf16 *p, __bf16 v)
{
  return __atomic_fetch_add(p, v, __ATOMIC_SEQ_CST); // expect-error: integral
}
#elif defined HALF_AND_FETCH
_Float16 f_and(_Float16 *p, _Float16 v)
{
  return __atomic_and_fetch(p, v, __ATOMIC_SEQ_CST); // expect-error: integral
}
#elif defined EXPECT_LVALUE
void f_expect(long x)
{
  __builtin_expect(x, 0) = 3; // expect-error: lvalue
}
#endif
int main(void) { return 0; }
