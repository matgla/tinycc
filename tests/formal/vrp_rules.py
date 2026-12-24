"""Local proof obligations of ssa:vrp (source/opt/ssa/cfg/vrp.c), proved by Z3 on the real widths.

A rule is (precondition, conclusion); it holds when "precondition and not conclusion" is unsatisfiable.
Intervals are the C code's int64 ones.  The rules are transcribed by hand: a change in vrp.c needs the
same change here.  A "control" must be refuted -- it shows that the precondition is needed.

  python3 -m venv v && v/bin/pip install z3-solver && v/bin/python tests/formal/vrp_rules.py

See docs/plans/formal_checks.md.  Exit status 1 when a rule is refuted, a control proved, or Z3 gives up."""
from z3 import *
import sys
import time
W=32; D=64
x,y=BitVecs('x y',W)
xl,xh,yl,yh=BitVecs('xl xh yl yh',D)
k=BitVec('k',W); K=SignExt(32,k)
mn=BitVecVal(-2**31,D); mx=BitVecVal(2**31-1,D)
S=lambda v:SignExt(32,v)
def In(v,l,h): return And(l<=S(v),S(v)<=h)
R=lambda l,h:And(mn<=l,l<=h,h<=mx)
fx=And(R(xl,xh),In(x,xl,xh)); fy=And(R(yl,yh),In(y,yl,yh))
P=[]
def rule(n,pre,post): P.append((n,pre,post))
fit=lambda l,h:And(l>=mn,h<=mx)
rule('ADD no-wrap interval',And(fx,fy,fit(xl+yl,xh+yh)),In(x+y,xl+yl,xh+yh))
rule('SUB no-wrap interval',And(fx,fy,fit(xl-yh,xh-yl)),In(x-y,xl-yh,xh-yl))
nov=lambda t:And(t>=mn,t<=mx)
rule('ADD nsw clamp',And(fx,fy,nov(S(x)+S(y))),In(x+y,If(xl+yl<mn,mn,xl+yl),If(xh+yh>mx,mx,xh+yh)))
rule('SUB nsw, b<=a => >=0',And(y<=x,nov(S(x)-S(y))),x-y>=0)
rule('SUB nsw, b<a => >=1',And(y<x,nov(S(x)-S(y))),x-y>=1)
rule('SUB b<=a WITHOUT nsw (control: must fail)',y<=x,x-y>=0)
kk=And(k>0); sh=And(k>=0,k<=31)
lo=If(k<0,xh,xl)*K; hi=If(k<0,xl,xh)*K
rule('MUL #k',And(fx,fit(lo,hi),k==BitVecVal(37,W)),In(x*k,lo,hi))
rule('MUL #-k',And(fx,fit(lo,hi),k==BitVecVal(-37,W)),In(x*k,lo,hi))
for c in (3,7,1000):
  C=BitVecVal(c,W); CD=BitVecVal(c,D)
  rule(f'DIV #{c}',fx,In(x/C,xl/CD,xh/CD))
  rule(f'UDIV #{c}, x>=0',And(fx,xl>=0),In(UDiv(x,C),xl/CD,xh/CD))
  rule(f'IMOD #{c}',fx,In(SRem(x,C),If(xl>=0,BitVecVal(0,D),-(CD-1)),If(xh<=0,BitVecVal(0,D),CD-1)))
  rule(f'IMOD #-{c}',fx,In(SRem(x,-C),If(xl>=0,BitVecVal(0,D),-(CD-1)),If(xh<=0,BitVecVal(0,D),CD-1)))
rule('IMOD #INT_MIN',fx,In(SRem(x,BitVecVal(-2**31,W)),If(xl>=0,BitVecVal(0,D),-(BitVecVal(2**31-1,D))),If(xh<=0,BitVecVal(0,D),BitVecVal(2**31-1,D))))
rule('UMOD #k',k>0,In(URem(x,k),BitVecVal(0,D),K-1))
rule('AND #k',And(fx,k>=0),In(x&k,BitVecVal(0,D),If(And(xl>=0,xh<K),xh,K)))
def fill(v):
  for s in (1,2,4,8,16): v=v|LShR(v,s)
  return v
m=fill(Extract(31,0,xh)|k)
rule('OR #k',And(fx,xl>=0,k>=0),In(x|k,If(xl>K,xl,K),If(m==0,BitVecVal(1,D),S(m))))
rule('XOR #k',And(fx,xl>=0,k>=0),In(x^k,BitVecVal(0,D),If(m==0,BitVecVal(1,D),S(m))))
rule('SHL #k',And(fx,sh,fit(xl<<K,xh<<K)),In(x<<k,xl<<K,xh<<K))
rule('SAR #k',And(fx,sh),In(x>>k,xl>>K,xh>>K))
rule('SHR #k',And(sh,k>=1),In(LShR(x,k),BitVecVal(0,D),S(LShR(BitVecVal(-1,W),k))))
rule('barrel LSR of x<0',And(fx,xh<0,sh,k>=1),In(LShR(x,k),S(LShR(Extract(31,0,xl),k)),S(LShR(Extract(31,0,xh),k))))
lt=lambda a,b:a<b
rule('verdict ULT const: same-sign endpoints',And(fx,(xl<0)==(xh<0),ULT(xl,K),ULT(xh,K)),ULT(x,k))
rule('verdict ULT const, straddling (control: must fail)',And(fx,ULT(xl,K),ULT(xh,K)),ULT(x,k))
rule('interval ULT c>0',And(k>0,ULT(x,k)),In(x,BitVecVal(0,D),K-1))
rule('interval ULE c>=0',And(k>=0,ULE(x,k)),In(x,BitVecVal(0,D),K))
rule('verdict2 LT => 1',And(fx,fy,xh<yl),x<y)
rule('refine ULT: a under b.hi',And(fx,fy,yl>=0,ULT(x,y)),In(x,BitVecVal(0,D),yh-1))
rule('refine ULT: b over a.lo',And(fx,fy,yl>=0,xl>=0,ULT(x,y)),In(y,xl+1,yh))
rule('DIV 2^n -> SHR',And(x>=0,k>=1,k<=30),x/(BitVecVal(1,W)<<k)==LShR(x,k))
rule('IMOD 2^n -> AND',And(x>=0,k>=1,k<=30),SRem(x,BitVecVal(1,W)<<k)==x&((BitVecVal(1,W)<<k)-1))
rule('x % y -> x',And(x>=0,x<y),And(SRem(x,y)==x,x/y==0))
rule('x %u k -> x, k>=2^31',And(x>=0,k<0),And(URem(x,k)==x,UDiv(x,k)==0))
w=y-x; nw=nov(S(y)-S(x)); ns=nov(S(x)+S(y))
for n,h in (('DIV2',w/2),('SAR1',w>>1),('SHR1',LShR(w,1)),('SAR5',w>>5)):
  rule(f'midpoint span {n}',And(x<=y,nw),And(x<=x+h,x+h<=y)); rule(f'midpoint span {n} strict',And(x<y,nw),x+h<=y-1)
rule('midpoint (x+y)/2',And(x<=y,ns),And(x<=(x+y)/2,(x+y)/2<=y))
rule('midpoint (x+y)>>1 strict',And(x<y,ns),And(x<=(x+y)>>1,(x+y)>>1<=y-1))
rule('midpoint (x+y)/2 strict (control: must fail)',And(x<y,ns),(x+y)/2<=y-1)
sg=BitVecVal(1,W)<<k
rule('x & K == 0 bounds x',And(k>=0,k<=30,S(x)>=-S(sg),S(x)<=S(sg)-1,(y&sg)!=0,ULT(y,sg<<1),(x&y)==0),And(x>=0,x<=(~y&(sg-1))))
b=BitVec('b',D); c=BitVec('c',D); sm=And(b>-2**40,b<2**40)
s3=And(b>=-2**31,b<2**31)
rule('induction SAR, lower, bound in int32',And(sh,s3,S(x)>=b<<K),S(x>>k)>=b)
rule('induction SAR, upper, bound in int32',And(sh,s3,S(x)<=(b<<K)+(BitVecVal(1,D)<<K)-1),S(x>>k)<=b)
# before 8757238550 sv_ind_vr let the bound leave int32
rule('induction SAR, lower, any bound (control: must fail)',And(sh,sm,S(x)>=b<<K),S(x>>k)>=b)
for c in (3,10):
  C=BitVecVal(c,W)
  rule(f'induction DIV #{c}, lower',And(sm,S(x)>=b*c),S(x/C)>=b)
  rule(f'induction DIV #{c}, upper',And(sm,S(x)<=If(b>=0,b*c+c-1,b*c)),S(x/C)<=b)
rule('chain w-1 <u w <=u y, w!=0',And(x!=0,ULE(x,y)),ULT(x-1,y))
rule('chain w+1 <=u y when w <u y',ULT(x,y),ULE(x+1,y))
a64,b64,al,ah,bl,bh=BitVecs('a64 b64 al ah bl bh',64)
U=lambda v,l,h:And(ULE(l,v),ULE(v,h))
f2=And(U(a64,al,ah),U(b64,bl,bh)); M=BitVecVal(-1,64)
def fill64(v):
  for s in (1,2,4,8,16,32): v=v|LShR(v,s)
  return v
f=fill64(ah|bh); s_=ah+bh
rule('u64 ADD',And(f2,ULE(ah,M-bh)),U(a64+b64,al+bl,ah+bh))
rule('u64 OR',f2,U(a64|b64,If(UGT(al,bl),al,bl),If(And(ULE(ah,M-bh),ULT(s_,f)),s_,f)))
rule('u64 AND',f2,ULE(a64&b64,If(ULT(ah,bh),ah,bh)))
rule('u64 XOR',f2,ULE(a64^b64,f))
rule('u64 SUB al>=bh',And(f2,UGE(al,bh)),U(a64-b64,al-bh,ah-bl))
rule('u64 SUB guarded',And(f2,UGE(ah,bl),UGE(a64,b64)),ULE(a64-b64,ah-bl))
n,c1,c2=BitVecs('n c1 c2',64); cn=And(ULE(c1,n),ULE(n,c2),ULE(c2,63))
rule('u64 SHL',And(f2,cn,ULE(ah,LShR(M,c2))),U(a64<<n,al<<c1,ah<<c2))
rule('u64 SHR',And(f2,cn),U(LShR(a64,n),LShR(al,c2),LShR(ah,c1)))
rule('u64 UMOD',And(f2,bh!=0,b64!=0),ULE(URem(a64,b64),If(ULT(bh-1,ah),bh-1,ah)))
ok=bad=to=0
for n_,pre,post in P:
  s=Solver(); s.set('timeout',60000); s.add(pre,Not(post)); t=time.time(); r=s.check()
  ctl='control' in n_
  st={'unsat':'PROVED','sat':'REFUTED','unknown':'timeout'}[str(r)]
  good=(r==sat) if ctl else (r==unsat)
  ok+=good; to+=(r==unknown); bad+=(not good and r!=unknown)
  print(f'{"ok " if good else "?? "}{st:8}{time.time()-t:6.1f}s  {n_}', '' if r!=sat else s.model() if not ctl else '',flush=True)
print(len(P),'rules: ok',ok,'bad',bad,'timeout',to)
sys.exit(1 if bad or to else 0)
