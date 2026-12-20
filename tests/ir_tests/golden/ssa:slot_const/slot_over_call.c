/* ssa:slot_const: source/opt/ssa/memory/slot_const.c takes a frame slot's
 * constant over a call and a loop when the slot's object does not escape.
 * `a[0]` has one store that dominates its read: the read becomes #3.  `b[0]`
 * is stored again in the loop, so its read stays. */
extern int sink(int);

int main(void) {
    int a[2], b[2];
    a[0] = 3;
    b[0] = 4;
    while (sink(b[1]) < 0)
        b[0] = sink(a[1]);
    return a[0] + b[0];
}
