"""-Wlifetime against exact oracles: null, borrowing, and what an out / inout parameter points at.

The companion of lifetime_core.py (owners only).  Every program of a small calculus is compiled and the answer
compared with the union over all paths: c() is opaque, so every path of the CFG is feasible.

  python3 tests/formal/borrow_core.py [--family F] [--every N] [--show N] [-O2 ...]

Families (the state; what is an error):
  null    `char *?p`, q a parameter that may be null, n one that may not be: need(p) on a path where p is null
  borrow  owners a (malloc) and b (null), v a view of either: v used after its owner was freed or moved
  out     `out int *r`: returning on a path that did not write *r, reading it before
  inout   `inout struct S *s`, s->p an owner: s->p freed and left for the caller, used after, overwritten while it owns
  target  the same through `inout char *?owned *r`: docs/bugs/yasc-owned-target-of-parameter-not-followed.md

The null check knows each variable by itself: `p = q; if (q) need(p);` and the branch of `p = n; if (!p)` are rejected
and counted as "a relation of two variables", not as a failure.

Counted: exact; accepted, has an error (a hole: fails); rejected, clean (a false positive: fails)."""
import argparse
import collections
import itertools
import re
import resource
import subprocess
import sys
import tempfile
from pathlib import Path

TCC = str(Path(__file__).resolve().parents[2] / 'armv8m-tcc')
# the libc contracts, not the compiler's system libc (tests/ir_tests/yasc_libc/stdlib.h)
LIBC = ('-isystem', str(Path(__file__).resolve().parents[1] / 'ir_tests' / 'yasc_libc'))
CHUNK = 30  # programs per file: below 8 KB, one read of the lexer (71e915d47e)
HEAD = '''#include <stdlib.h>
@discard int use(char *?p);
@discard int need(char *p);
int c(void);
struct S { char *?owned p; };
'''


# Each family: parameters, prologue, {statement: (text, step)}, the states at the start, the check at a return,
# conditions besides c() ({text: which states pass}).  A step returns the next state; it adds to err what is wrong.
def null_family():
    def need(s, err):
        if s[0] == 'N':
            err.add('null')
        return s

    either = {('N', 'N'), ('V', 'V')}
    null, valid = (lambda q: {('N', 'V')} if q else q), (lambda q: {('V', 'V')} if q else q)
    return dict(loose=lambda s, states: either if s == 'pq' and states else states,
                loose_conds={'p': (valid, null), '!p': (null, valid), 'q': (lambda q: q, lambda q: q)},
                params='char *?q, char *n', pre='char *?p = q; need(n);',
                stmts={'pq': ('p = q;', lambda s, e: (s[1], s[1])), 'pn': ('p = n;', lambda s, e: ('V', s[1])),
                       'p0': ('p = nullptr;', lambda s, e: ('N', s[1])), 'need': ('need(p);', need),
                       'use': ('use(p);', lambda s, e: s)},
                start={('N', 'N'), ('V', 'V')}, end=lambda s, e: None,
                conds={'p': lambda s: s[0] == 'V', '!p': lambda s: s[0] == 'N', 'q': lambda s: s[1] == 'V'})


def borrow_family():
    # (a, b, v): O owns, N null, M moved or freed; v: what it borrows from, 0 nothing, X a dead owner
    def give(i):
        def f(s, e):
            s = list(s)
            if s[i] == 'M':
                e.add('use')
            if s[2] == 'ab'[i]:
                s[2] = 'X'
            s[i] = 'M'
            return tuple(s)
        return f

    def view(i):
        def f(s, e):
            if s[i] == 'M':
                e.add('use')
            return (s[0], s[1], 'ab'[i] if s[i] == 'O' else '0')
        return f

    def move(i, k):
        def f(s, e):
            v = s[i]
            if s[k] == 'O':
                e.add('leak')
            s = list(give(i)(s, e))
            if s[2] == 'ab'[k]:
                s[2] = 'X'
            s[k] = v if v != 'M' else 'N'
            return tuple(s)
        return f

    def fresh(s, e):
        if s[0] == 'O':
            e.add('leak')
        return ('O', s[1], 'X' if s[2] == 'a' else s[2])

    def usev(s, e):
        if s[2] == 'X':
            e.add('dead view')
        return s

    def end(s, e):
        if 'O' in s[:2]:
            e.add('leak')

    return dict(params='void', pre='char *?owned a = malloc(1); char *?owned b = nullptr; char *?v = nullptr;',
                stmts={'fa': ('free(a);', give(0)), 'fb': ('free(b);', give(1)), 'va': ('v = a;', view(0)),
                       'vb': ('v = b;', view(1)), 'v0': ('v = nullptr;', lambda s, e: (s[0], s[1], '0')),
                       'uv': ('use(v);', usev), 'mab': ('b = move(a);', move(0, 1)), 'na': ('a = malloc(2);', fresh)},
                start={('O', 'N', '0'), ('N', 'N', '0')}, end=end, conds={}, tail='free(a); free(b);', steps=('fa', 'fb'))


def out_family():
    def read(s, e):
        if s == 'U':
            e.add('read')
        return s
    return dict(params='out int *r', pre='',
                stmts={'w': ('*r = 1;', lambda s, e: 'W'), 'rd': ('use(*r ? "a" : "b");', read),
                       'x': ('use("");', lambda s, e: s)},
                start={'U'}, end=lambda s, e: s == 'U' and e.add('unwritten'), conds={})


def target_family(param, place):
    def give(s, e):
        if s[0] == 'M':
            e.add('use')
        return 'M0' if s == 'N' else 'M'  # a freed null may stay

    def look(s, e):
        if s[0] == 'M':
            e.add('use')
        return s

    def put(new):
        def f(s, e):
            if s == 'O':
                e.add('leak')
            return new
        return f
    return dict(params=param, pre=f'use({place});',
                stmts={'f': (f'free({place});', give), 'u': (f'use({place});', look), 'n': (f'{place} = malloc(1);', put('O')),
                       'z': (f'{place} = nullptr;', put('N'))},
                start={'O', 'N'}, end=lambda s, e: s == 'M' and e.add('left freed'), conds={})


FAMILIES = {'null': null_family, 'borrow': borrow_family, 'out': out_family,
            'inout': lambda: target_family('inout struct S *s', 's->p'),
            'target': lambda: target_family('inout char *?owned *r', '*r')}


def programs(f):
    """Straight lines of three; one if / if-else / while with at most one statement before and after."""
    s = list(f['stmts'])
    yield from itertools.product(s, repeat=3)
    one = [()] + [(x,) for x in s]
    for pre, post in itertools.product(one, one):
        for cond in ['c()', *f['conds']]:
            for body in [(x,) for x in s + ['R']] + list(itertools.product(s, s + ['R'])):
                yield pre + (('if', cond, body, ()),) + post
                if 'R' not in body:
                    yield pre + (('while', cond, body),) + post
            for x, y in itertools.product(s + ['R'], s + ['R']):
                yield pre + (('if', cond, (x,), (y,)),) + post


def text(f, block):
    out = []
    for s in block:
        if s == 'R':
            out.append(f.get('tail', '') + ' return;')
        elif isinstance(s, str):
            out.append(f['stmts'][s][0])
        else:
            out.append(f'{s[0]} ({s[1]}) {{ {text(f, s[2])} }}')
            if s[0] == 'if' and s[3]:
                out.append(f'else {{ {text(f, s[3])} }}')
    return ' '.join(out)


def leave(f, states, err):
    for s in states:
        for x in f.get('steps', ()):
            s = f['stmts'][x][1](s, err)
        f['end'](s, err)


def run(f, block, states, err, loose=False):
    for s in block:
        if not states:
            return states
        if s == 'R':
            leave(f, states, err)
            return set()
        if isinstance(s, str):
            states = {f['stmts'][s][1](x, err) for x in states}
            if loose:
                states = f['loose'](s, states)
            continue
        test = f['conds'].get(s[1])
        yes = (lambda q: q) if not test else (lambda q: {x for x in q if test(x)})
        no = (lambda q: q) if not test else (lambda q: {x for x in q if not test(x)})
        if loose and s[1] in f['loose_conds']:
            yes, no = f['loose_conds'][s[1]]
        if s[0] == 'if':
            states = run(f, s[2], yes(states), err, loose) | run(f, s[3], no(states), err, loose)
        else:
            seen = new = set(states)
            while new:
                new = run(f, s[2], yes(new), err, loose) - seen
                seen = seen | new
            states = no(seen)
    return states


def oracle(f, p, loose=False):
    err = set()
    leave(f, run(f, p, set(f['start']), err, loose), err)
    return err


def asan_built(tcc):
    """ASan reserves terabytes of address space: no RLIMIT_AS for such a compiler"""
    return b"__asan_init" in Path(tcc).read_bytes()


def limits():
    if not asan_built(TCC):
        resource.setrlimit(resource.RLIMIT_AS, (1 << 30, 1 << 30))


def compile_chunk(f, chunk, flags, tmp):
    """per program: what the compiler said"""
    path = Path(tmp) / 'p.yc'
    path.write_text(HEAD + ''.join(
        f'void f{i}({f["params"]}) {{ {f["pre"]} {text(f, p)} {f.get("tail", "")} }}\n' for i, p in enumerate(chunk)))
    r = subprocess.run([TCC, *LIBC, '-Wno-missing-prototypes', '-Wno-unused', '-Wno-param-access', *flags, '-c', '-fmax-errors=0',
                        str(path), '-o', str(path.with_suffix('.o'))],
                       capture_output=True, text=True, timeout=60, preexec_fn=limits)
    assert r.returncode in (0, 1) and 'Sanitizer' not in r.stderr, r.stderr[-4000:]
    got = [[] for _ in chunk]
    for m in re.finditer(r'p\.yc:(\d+)(?::\d+)?: (?:error|warning): (.*)', r.stderr):
        i = int(m[1]) - 1 - HEAD.count('\n')
        assert i >= 0, m[0]
        got[i].append(m[2])
    return got


def sweep(f, every, flags):
    stats, failed = collections.Counter(), []
    todo = list(programs(f))[::every]
    with tempfile.TemporaryDirectory() as tmp:
        for lo in range(0, len(todo), CHUNK):
            chunk = todo[lo:lo + CHUNK]
            for p, got in zip(chunk, compile_chunk(f, chunk, flags, tmp)):
                want = oracle(f, p)
                kind = ('exact' if bool(want) == bool(got) else
                        'ACCEPTED, has an error' if want else
                        'rejected for a relation of two variables' if 'loose' in f and oracle(f, p, True) else
                        'REJECTED, clean')
                stats[kind] += 1
                if kind[:8].isupper():
                    failed.append((kind, f'{f["pre"]} {text(f, p)} {f.get("tail", "")}', sorted(want), got))
    return len(todo), stats, failed


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--family', default='all', help=', '.join(FAMILIES) + ', all (without target)')
    ap.add_argument('--every', type=int, default=1)
    ap.add_argument('--show', type=int, default=20)
    args, flags = ap.parse_known_args()
    bad = 0
    for name, make in FAMILIES.items():
        if args.family not in (name, 'all') or (args.family == 'all' and name == 'target'):
            continue
        n, stats, failed = sweep(make(), args.every, flags)
        print(name, n, 'programs', dict(stats))
        for x in sorted(failed, key=lambda x: len(x[1]))[:args.show]:
            print(' ', *x, sep=' | ')
        bad += len(failed)
    return bad != 0


if __name__ == '__main__':
    sys.exit(main())
