#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Native monotonic runtime split against exact Python integer ratios."""
import random
import unittest
from test_math54 import WideGuest, R, W


class CPUTime(WideGuest):
    header = 'k3_cputime'
    sources = WideGuest.sources + ['cputime.c']

    def test_deadline_rollover(self):
        rng = random.Random(540027)
        code = '__k3_u54 a,b;int main(void){'
        for a in [0, R-1, R, W//2, W-1, rng.randrange(W)]:
            for delta in [0, 1, -1, W//2, -W//2, rng.randrange(W)]:
                b = (a+delta) % W
                for name,val in [('a',a),('b',b)]:
                    code += f'{name}.low={val%R}UL;{name}.high={val//R}UL;'
                code += f'if(k3_deadline_before(&a,&b)!={int(0 < delta%W <= W//2)})return -1;'
        self.execute(code+'return 42;}')

    def test_monotonic_split(self):
        rng = random.Random(270054)
        cases = [(0,0,9,0,0),(0,2,100,0,0),(1,0,100,7,11),(2,8,50,42,1),
                 (7,1,100,0,75),(2,9,9,2,7),(1,2,7,3,9),(R,1,R+1,R-1,0),
                 (W-2,1,W-1,0,0),(1,W-2,W-1,0,0),(W-1,1,1,0,0),
                 (1,0,1,W-1,1),(1,0,1,W-R,R)]
        for _ in range(12):
            run = rng.randrange(1,W)
            pu = rng.randrange(run)
            cases.append((rng.randrange(W//2),rng.randrange(W//2),run,pu,rng.randrange(run-pu)))
        code = '__k3_u54 u,s,r,pu,ps;int main(void){'
        for user,system,runtime,old_u,old_s in cases:
            for name,val in zip(['u','s','r','pu','ps'],[user,system,runtime,old_u,old_s]):
                code += f'{name}.low={val%R}UL;{name}.high={val//R}UL;'
            ok = old_u+old_s<W and (runtime<=old_u+old_s or user+system<W)
            if ok and runtime>old_u+old_s:
                scaled = system*runtime//(system+user) if system else 0
                old_s = min(runtime-old_u,max(old_s,scaled))
                old_u = runtime-old_s
            code += f'if(k3_cputime_adjust(&u,&s,&r,&pu,&ps)!={int(ok)})return -1;'
            for name,val in [('pu',old_u),('ps',old_s)]:
                code += f'if({name}.low!={val%R}UL || {name}.high!={val//R}UL)return -2;'
        self.execute(code+'return 42;}')

    def test_checked_aliasing(self):
        self.execute(f'''__k3_u54 n,m;int main(void){{
            n.low={R-1}UL;n.high={R-2}UL;m.low=1;m.high=0;
            if(!k3_u54_add(&n,&m,&n) || n.low || n.high!={R-1}UL)return -1;
            m.high=1;
            if(k3_u54_add(&n,&m,&m) || m.low!=1 || m.high!=1)return -2;
            return 42;}}''')


if __name__ == '__main__':
    unittest.main(verbosity=2)
