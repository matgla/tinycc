#include <stdio.h>

/* Report: docs/bugs/attribute-empty-list-entry-rejected.md
 * GCC/Clang allow empty comma-separated entries inside __attribute__((...));
 * parse_attribute rejected them with "attribute name expected". */

void __attribute__((,unused)) f(void) {}
void __attribute__((unused,,noinline)) g(void) {}

/* Trailing empty entries, and an attribute with arguments after an empty
 * entry: the empty entry must be skipped, not swallow or break parsing. */
void __attribute__((unused,)) h(void) {}
int __attribute__((,aligned(16))) ax;

int main(void) {
    f(); g(); h();
    printf("ok %d\n", ((unsigned long)&ax & 15) == 0);
    return 0;
}