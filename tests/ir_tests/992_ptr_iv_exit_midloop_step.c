/* ssa:ptr_iv_exit_subst: the pointer IV's final value is init + step*trip_count,
 * but the pointer is stepped once per loop-body traversal while the counter is
 * stepped trip_count times.  When the exit test sits mid-loop and the pointer
 * step is before it while the counter step is after it, the pointer is stepped
 * trip_count + 1 times, so the substitution is off by one step. */
#include <stdio.h>

__attribute__((noinline)) void fill(int *a){ for(int k=0;k<40;k++) a[k]=k*3+1; }

/* Report's reproducer: pointer step before the mid-loop exit test, counter
 * step after it -> pointer stepped 6 times, substitution said 5. */
__attribute__((noinline)) int f_ptr_before_exit(int n){
  int a[40]; fill(a);
  int *p=a; int i=0;
  for(;;){ p++; if(i>=5) break; i++; }
  return (int)(p-a)+n+*p;
}

/* Same shape walking backwards: the missing check must not depend on the
 * step's sign. */
__attribute__((noinline)) int f_ptr_backward(int n){
  int a[40]; fill(a);
  int *p=a+39; int i=0;
  for(;;){ p--; if(i>=5) break; i++; }
  return (int)(p-a)+n+*p;
}

/* Do-while form: both steps before the bottom exit test -- both run exactly
 * trip_count times, the substitution stays correct here. */
__attribute__((noinline)) int f_both_before(int n){
  int a[40]; fill(a);
  int *p=a; int i=0;
  do { p++; i++; } while(i<5);
  return (int)(p-a)+n+*p;
}

/* Top-tested for: both steps after the header exit test -- correct. */
__attribute__((noinline)) int f_top_tested(int n){
  int a[40]; fill(a);
  int *p=a;
  for(int i=0;i<5;i++) p++;
  return (int)(p-a)+n+*p;
}

/* Mid-loop exit with both steps after the test: the exit traversal skips both,
 * both run trip_count times -- correct. */
__attribute__((noinline)) int f_both_after(int n){
  int a[40]; fill(a);
  int *p=a; int i=0;
  for(;;){ if(i>=5) break; p++; i++; }
  return (int)(p-a)+n+*p;
}

/* The same missing check in ssa:loop_unroll (try_unroll_loop_ivs): the unroll
 * emits trip_count copies of the body, but the part before the exit test runs
 * trip_count + 1 times (docs/bugs/loop-unroll-test-after-body-start.md, kept
 * unchanged). */
#define NI __attribute__((noinline))
NI int unroll_f(int s) {
  int i = 0;
  while (1) { s += 1; if (i >= 4) break; s += 10; i++; }
  return s * 10 + i;
}
NI int unroll_g(int *a) {
  int i = 0, s = 0;
  while (1) { s += a[i]; if (i >= 3) break; a[i + 4] = s; i++; }
  return s * 10 + i + a[5];
}

int main(void){
  int a[16]={1,2,3,4,5,6,7,8};
  printf("%d %d %d %d %d\n",
         f_ptr_before_exit(5), f_ptr_backward(5),
         f_both_before(5), f_top_tested(5), f_both_after(5));
  printf("%d %d\n", unroll_f(0), unroll_g(a));
  return 0;
}