"""-Wlifetime against an exact oracle, on every small program of a core calculus.

Two owned places a, b (a = malloc, b = null); statements: free, use, a = malloc / null, move both ways,
return; one `if (c())` (with or without else) or `while (c())`, with up to one statement before and after,
and all straight lines of three.  c() is opaque, so every CFG path is feasible and the exact answer is the
union over all paths (docs/plans/formal_checks.md, part 3).

Fails on a program with an error that is accepted, a clean one that is rejected, or a missing/extra
(kind, place) other than the leaks of a program already reported for a use after move or free.

  python3 tests/formal/lifetime_core.py [--shape S] [--every N] [-O2 ...]     (10 s a shape, needs ./armv8m-tcc)

Shapes (what a and b are): local; member (two members of a struct), array (two elements), nested (members of
two structs in a struct), far (a local and a member).  calls: locals, and free and use go through small
functions, once always_inline and once noinline; both must give the oracle's answer.
--every N takes each Nth program."""
import argparse
import collections
import itertools
import re
import subprocess
import sys
import tempfile
from pathlib import Path
TCC = str(Path(__file__).resolve().parents[2] / 'armv8m-tcc')
# the libc contracts, not the compiler's system libc (tests/ir_tests/yasc_libc/stdlib.h)
LIBC = ('-isystem', str(Path(__file__).resolve().parents[1] / 'ir_tests' / 'yasc_libc'))
CHUNK = 40  # programs per file: below 8 KB, one read of the lexer (71e915d47e)
A=['fa','fb','ua','ub','na','ma','mab','mba','za','R']
TXT={'fa':'free(a);','fb':'free(b);','ua':'use(a);','ub':'use(b);','na':'a = malloc(2);','ma':'a = nullptr;',
     'mab':'b = move(a);','mba':'a = move(b);','za':'free(move(a));','R':'return;'}
FORGET = False  # a moved null counts as owning: docs/bugs/yasc-null-forgotten-by-move-of-member.md
def step(s,st,err):
    """st=(a,b) -> st' ; err: set of (kind,var)"""
    a,b=st
    if s in('fa','za'):
        if a=='M': err.add(('use','a'))
        return ('M',b)
    if s=='fb':
        if b=='M': err.add(('use','b'))
        return (a,'M')
    if s=='ua':
        if a=='M': err.add(('use','a'))
        return st
    if s=='ub':
        if b=='M': err.add(('use','b'))
        return st
    if s in('na','ma'):
        if a=='O': err.add(('leak','a'))
        return ('O' if s=='na' else 'N',b)
    if s=='mab':
        if a=='M': err.add(('use','a'))
        if b=='O': err.add(('leak','b'))
        return ('M','O' if FORGET and a=='N' else a if a!='M' else 'N')
    if s=='mba':
        if b=='M': err.add(('use','b'))
        if a=='O': err.add(('leak','a'))
        return ('O' if FORGET and b=='N' else b if b!='M' else 'N','M')
def end(st,err):
    for v,x in zip('ab',st):
        if x=='O': err.add(('leak',v))
def run(block,sts,err):
    for s in block:
        if not sts: return sts      # unreachable
        if isinstance(s,tuple):
            if s[0]=='if':
                sts=run(s[1],sts,err)|run(s[2],sts,err)
            else:
                seen=set(sts); fr=set(sts)
                while fr:
                    fr=run(s[1],fr,err)-seen; seen|=fr
                sts=seen
        elif s=='R':
            for st in sts:end(st,err)
            return set()
        else:
            sts={step(s,st,err) for st in sts}
    return sts
def txt(b):
    o=''
    for s in b:
        if isinstance(s,tuple):
            o+=' if (c()) {'+txt(s[1])+' }'+(' else {'+txt(s[2])+' }' if s[2] else '') if s[0]=='if' else ' while (c()) {'+txt(s[1])+' }'
        else:o+=' '+TXT[s]
    return o
SHAPES = {  # name: (type definitions, the declarations in the function, place a, place b)
    'local': ('', 'char *?owned a = malloc(1); char *?owned b = nullptr;', 'a', 'b'),
    'member': ('struct S { char *?owned p; char *?owned q; };', 'struct S s = {.p = malloc(1), .q = nullptr};', 's.p', 's.q'),
    'array': ('struct E { char *?owned p; };', 'struct E e[2] = {{malloc(1)}, {nullptr}};', 'e[0].p', 'e[1].p'),
    'nested': ('struct I { int k; char *?owned p; }; struct O { struct I i, j; };',
               'struct O o = {.i = {1, malloc(1)}, .j = {2, nullptr}};', 'o.i.p', 'o.j.p'),
    'far': ('struct I { int k; char *?owned p; };', 'char *?owned a = malloc(1); struct I s = {1, nullptr};', 'a', 's.p'),
}
CALLS = ('%s static void dofree(char *?owned p) { free(p); } '
         '%s static void douse(char *?p) { use(p); }')
CALLTXT = {'fa': 'dofree(move(a));', 'fb': 'dofree(move(b));', 'ua': 'douse(a);', 'ub': 'douse(b);',
           'za': 'dofree(move(a));'}


def place(text, a, b):
    return re.sub(r'\b([ab])\b(?! \*)', lambda m: {'a': a, 'b': b}[m[1]], text)


def progs():
    S=[(x,) for x in A]; noR=[x for x in A if x!='R']
    for p in itertools.product(noR,repeat=3): yield p
    for pre in [()]+[(x,) for x in noR]:
      for post in [()]+[(x,) for x in noR]:
        for t in S+[p for p in itertools.product(noR,A)]:
            yield pre+(('if',t,()),)+post
            if 'R' not in t: yield pre+(('while',t),)+post
        for t in S:
            for e in S: yield pre+(('if',t,e),)+post
def check(chunk, flags, tmp, shape, attr):
    """per program: the set of (kind, var) the compiler reported, and its messages"""
    head = '#include <stdlib.h>\n@discard int use(char *?p);\nint c(void);\n'
    types, decl, pa, pb = SHAPES[shape]
    head += types + (CALLS % ((attr,) * 2) if attr else '') + '\n'
    src = head + ''.join(f'void f{i}(void) {{ {decl}{place(txt(p), pa, pb)} }}\n' for i, p in enumerate(chunk))
    names = {pa: 'a', pb: 'b'}
    path = Path(tmp) / 'p.yc'
    path.write_text(src)
    r = subprocess.run([TCC, *LIBC, *flags, '-Wno-missing-prototypes', '-Wno-unused', '-c', '-fmax-errors=0', str(path), '-o',
                        str(path.with_suffix('.o'))], capture_output=True, text=True)
    assert r.returncode in (0, 1), r.stderr
    got = [set() for _ in chunk]
    raw = [[] for _ in chunk]
    for line in r.stderr.splitlines():
        m = re.search(r'p\.yc:(\d+)(?::\d+)?: (error|warning): (.*)', line)
        if not m:
            assert 'note:' in line or not line.strip(), line
            continue
        i, text = int(m[1]) - 1 - head.count('\n'), m[3]
        raw[i].append(text)
        v = re.match(r"'([^']+)' (.*)", text)
        if v and 'leaks' in v[2]:
            got[i].add(('leak', names.get(v[1], v[1])))
        elif v and re.search('freed twice|after it was', v[2]):
            got[i].add(('use', names.get(v[1], v[1])))
        elif m[2] == 'error':
            got[i].add(('other', text))
    return got, raw


def oracle(p, forget):
    global FORGET
    FORGET = forget
    want = set()
    for st in run(p, {('O', 'N'), ('N', 'N')}, want):
        end(st, want)
    FORGET = False
    return want


def sweep(programs, flags, shape, attr):
    """(statistics, the failures)"""
    stats = collections.Counter()
    failed = []
    old = dict(TXT)
    if attr:
        TXT.update(CALLTXT)
    with tempfile.TemporaryDirectory() as tmp:
        for lo in range(0, len(programs), CHUNK):
            chunk = programs[lo:lo + CHUNK]
            for p, got, raw in zip(chunk, *check(chunk, flags, tmp, shape, attr)):
                want, loose = oracle(p, False), set()
                if got != want and shape != 'local':
                    loose = oracle(p, True)
                used = ('use' in {k for k, _ in got}) and want
                after_use = {m for m in want - got if m[0] == 'leak'} if used else set()
                more = {m for m in got - want if m[0] == 'leak'} if used else set()  # what was moved twice leaks, too
                kind = ('exact' if got == want else 'other leaks after a use error' if want - after_use == got - more else
                        'null forgotten by a move' if want <= got <= loose else
                        'ACCEPTED, has an error' if want and not got else
                        'REJECTED, clean' if got and not want else 'DIFFERENT REPORT')
                stats[kind] += 1
                if kind[:8].isupper():
                    failed.append((kind, place(txt(p), *SHAPES[shape][2:]), sorted(want), raw))
    TXT.update(old)
    return stats, failed


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--shape', default='local', help=', '.join(SHAPES) + ', calls, all')
    ap.add_argument('--every', type=int, default=1)
    ap.add_argument('--show', type=int, default=20)
    args, flags = ap.parse_known_args()
    programs = list(progs())[::args.every]
    bad = 0
    todo = [(s, '') for s in SHAPES if args.shape in (s, 'all')]
    if args.shape in ('calls', 'all'):
        todo += [('local', '__attribute__((always_inline))'), ('local', '__attribute__((noinline))')]
    for shape, attr in todo:
        stats, failed = sweep(programs, flags, shape, attr)
        print(shape, attr, len(programs), 'programs', dict(stats))
        for f in failed[:args.show]:
            print(*f, sep=' | ')
        bad += len(failed)
    return bad != 0


if __name__ == '__main__':
    sys.exit(main())
