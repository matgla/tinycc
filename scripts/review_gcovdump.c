/* review_gcovdump.c: for review_rtcov.py.  Writes the .gcda files of the objects built with --coverage
   -fprofile-info-section=gcov_info after the program, through newlib stdio (semihosting: the host file system). */
#include <gcov.h>
#include <stdio.h>
#include <stdlib.h>
/* weak: a program with only assembly runtime files (traced, not counted) has no gcov_info section */
extern const struct gcov_info *const __start_gcov_info[] __attribute__((weak));
extern const struct gcov_info *const __stop_gcov_info[] __attribute__((weak));
static void fname(const char *f, void *arg) { *(FILE **)arg = fopen(f, "wb"); }
static void dump(const void *d, unsigned n, void *arg) { FILE *f = *(FILE **)arg; if (f) fwrite(d, 1, n, f); }
static void *alloc(unsigned n, void *arg) { (void)arg; return malloc(n); }
static void gcov_dump_all(void) {
    for (const struct gcov_info *const *i = __start_gcov_info; i < __stop_gcov_info; i++) {
        FILE *f = 0; __gcov_info_to_gcda(*i, fname, dump, alloc, &f); if (f) fclose(f);
    }
}
void __gcov_exit(void) {}
void __gcov_init(void *p) { (void)p; }

/* the program's main is renamed __review_main (objcopy): the board exits by semihosting without running destructors */
extern int __review_main(int, char **);
int main(int argc, char **argv) { int r = __review_main(argc, argv); fflush(stdout); gcov_dump_all(); return r; }
