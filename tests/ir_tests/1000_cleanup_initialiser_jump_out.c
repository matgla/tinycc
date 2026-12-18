/* docs/bugs/cleanup-runs-on-variable-whose-initializer-jumped-out.md:
 * the cleanup of a variable whose initializer leaves the scope (return /
 * continue / break / goto) must not run: the object's initialization never
 * finished, and GCC and clang run the cleanup only once the declaration is
 * complete.  The ordinary cases (cleanup at scope exit, and on a jump after
 * the declaration completed) must still run it. */
#include <stdio.h>

static int n_ret, n_cont, n_break, n_goto, n_norm, n_post;

static void c_ret(int *p) { n_ret++; (void)p; }
static void c_cont(int *p) { n_cont++; (void)p; }
static void c_break(int *p) { n_break++; (void)p; }
static void c_goto(int *p) { n_goto++; (void)p; }
static void c_norm(int *p) { n_norm++; (void)p; }
static void c_post(int *p) { n_post++; (void)p; }

__attribute__((noinline)) int t_ret(int a)
{
    int x __attribute__((cleanup(c_ret))) = ({ if (a) return 7; 5; });
    return x;
}

__attribute__((noinline)) int t_cont(int a)
{
    int s = 0;
    for (int i = 0; i < 3; i++) {
        int x __attribute__((cleanup(c_cont))) = ({ if (a && i == 1) continue; i * 2; });
        s += x;
    }
    return s;
}

__attribute__((noinline)) int t_break(int a)
{
    int s = 0;
    for (int i = 0; i < 3; i++) {
        int x __attribute__((cleanup(c_break))) = ({ if (a && i == 1) break; i * 3; });
        s += x;
    }
    return s;
}

__attribute__((noinline)) int t_goto(int a)
{
    int s = 0;
    for (int i = 0; i < 3; i++) {
        int x __attribute__((cleanup(c_goto))) = ({ if (a && i == 1) goto out; i * 4; });
        s += x;
    }
out:
    return s;
}

/* the cleanup must still run: at ordinary scope exit, and on a jump after
 * the declaration completed */
__attribute__((noinline)) int t_norm(int a)
{
    int x __attribute__((cleanup(c_norm))) = 5;
    int y __attribute__((cleanup(c_norm))) = 6;
    if (a)
        return x + y;
    return x + y;
}

__attribute__((noinline)) int t_post(int a)
{
    int x __attribute__((cleanup(c_post))) = ({ 5; });
    if (a)
        return x;
    return 0;
}

int main(void)
{
    int r;
    r = t_ret(1); printf("ret  %d %d\n", r, n_ret);
    r = t_ret(0); printf("ret  %d %d\n", r, n_ret);
    r = t_cont(1); printf("cont %d %d\n", r, n_cont);
    r = t_cont(0); printf("cont %d %d\n", r, n_cont);
    r = t_break(1); printf("break %d %d\n", r, n_break);
    r = t_break(0); printf("break %d %d\n", r, n_break);
    r = t_goto(1); printf("goto %d %d\n", r, n_goto);
    r = t_goto(0); printf("goto %d %d\n", r, n_goto);
    r = t_norm(0); printf("norm %d %d\n", r, n_norm);
    r = t_norm(1); printf("norm %d %d\n", r, n_norm);
    r = t_post(1); printf("post %d %d\n", r, n_post);
    r = t_post(0); printf("post %d %d\n", r, n_post);
    return 0;
}