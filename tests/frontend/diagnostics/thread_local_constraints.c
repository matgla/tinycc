_Thread_local typedef int T;
_Thread_local void f(void);
void g(_Thread_local int x);
struct s
{
  _Thread_local int a;
};
void h(void)
{
  _Thread_local int no_linkage;
}
