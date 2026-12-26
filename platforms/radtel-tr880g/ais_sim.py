#!/usr/bin/env python3
"""Causal host simulator, NOT RF conformance or a wire-format SOTDMA decoder.
One slot per switch, one RX. Truth is owned exclusively by the harness.
First minute fixed A. Forecast uses only heard valid declarations and
complete observations; unseen channel is never marked QUIET.
Quick CI profile is intentionally shorter than the research acceptance run.
"""
import argparse
import csv
import random
from collections import Counter
from dataclasses import dataclass
from pathlib import Path

H = 2250
REWARD = 1000

def plan(a, b, cost=0, spans=None):
    """Known forecast, at most one candidate packet beginning per channel/slot.
    Each block reward counted once. Return actions (0 stay, -1 switch,
    >=1 complete packet block), and optimal values. Tie favors staying."""
    n = len(a)
    assert len(b) == n
    spans = spans or ([1]*n, [1]*n)
    val = [[0]*(n+1) for _ in range(2)]
    acts = [[0]*n for _ in range(2)]
    for s in range(n-1, -1, -1):
        for q, rewards in enumerate((a,b)):
            length = spans[q][s]
            stay = val[q][s+1]
            take = rewards[s] + val[q][s+length] if 1 <= length <= n-s else -1
            if take >= stay:
                stay, acts[q][s] = take, length
            sw = val[q^1][s+1]-cost
            if sw > stay:
                stay, acts[q][s] = sw, -1
            val[q][s] = stay
    return acts, (val[0][0],val[1][0])

@dataclass(frozen=True)
class Packet:
    uid: int
    mmsi: int
    slot: int
    channel: int
    span: int
    ok: bool
    # Normalized reservation event, NOT decoded M.1371 bits.
    repeat: int = 0
    expiry: int = 0

def generate(seed, frames, load_a, load_b):
    rng = random.Random(seed)
    n = H*frames
    starts = [{},{}]
    uid = 0
    for q, load in enumerate((load_a,load_b)):
        # Mix persistent announced traffic with independent unannounced traffic.
        periodic = set(rng.sample(range(H), round(H*load*.6)))
        for frame in range(frames):
            for i in range(H):
                recurring = i in periodic
                if not recurring and rng.random() >= load*.4/(1-load*.6):
                    continue
                slot = frame*H+i
                uid += 1
                starts[q][slot] = Packet(uid, 200000000+q*H+i if recurring else 300000000+uid,
                    slot,q,1,rng.random()>=.04,H if recurring else 0,
                    slot+2*H if recurring else slot)
    return starts

class Forecast:
    """No reference to truth, only normalized events from observed packets."""
    def __init__(self):
        self.res = {}
        self.observed = [bytearray(H),bytearray(H)] # 0 unknown, 1 quiet,2 valid,3 garbled
        self.heard = [0,0]
        self.valid = [0,0]
    def observe(self,q,s,result,p=None):
        self.observed[q][s%H]=result
        self.heard[q]+=1
        self.valid[q]+=int(result==2)
        if p is not None and result==2:
            key=(q,p.mmsi)
            self.res.pop(key,None)
            if p.repeat and p.expiry>=s+p.repeat:
                self.res[key]=(s+p.repeat,p.expiry,p.repeat,p.span)
    def predict(self,s,n):
        # Laplace prior from actual complete observations only, no truth access.
        weights=[[round(REWARD*(self.valid[q]+1)/(self.heard[q]+10))]*n for q in range(2)]
        spans=[[1]*n for _ in range(2)]
        for q in range(2):
            for j in range(n):
                if not self.observed[q][(s+j)%H]:
                    weights[q][j]+=100
        expired=[]
        for key,(first,last,period,span) in self.res.items():
            q,_=key
            if last<s:
                expired.append(key)
                continue
            start=first+max(0,(s-first+period-1)//period)*period
            for t in range(start,min(last+1,s+n),period):
                weights[q][t-s]=950
                spans[q][t-s]=span
        for key in expired:
            del self.res[key]
        return weights,spans

def simulate(truth,frames,mode,block=8):
    """Compare modes on identical packet instances and precomputed PHY outcome.
    All metrics count unique instances. No access to other channel in AUTO.
    Replan on 225-slot cadence (host baseline, not final event-triggered executor)."""
    n=frames*H
    f=Forecast()
    q=int(mode=="B")
    s=0
    tune=0
    received=set()
    ids=set()
    plan_at=-1
    actions=None
    since=0
    last_heard=[-1,-1]
    explore_target=None
    explore_left=0
    per=Counter()
    while s<n:
        if mode=="auto":
            # Reserve a complete exploration block, not just a tune request.
            # Otherwise a stale plan may switch back before the first observation.
            if s>=H and explore_target is None:
                other=q^1
                if last_heard[other]<0 or s-last_heard[other]>=2*H:
                    explore_target=other
                    explore_left=8
                    actions=None
            if explore_target is not None:
                switch=q!=explore_target
            else:
                if s>=H and (actions is None or s-plan_at>=225):
                    w,span=f.predict(s,min(H,n-s))
                    actions,_=plan(*w,cost=10,spans=span)
                    plan_at=s
                switch=s>=H and actions[q][s-plan_at]==-1
        elif mode=="scan":
            switch=since>=block
        else:
            switch=False
        if switch:
            if s>=H: tune+=1
            q^=1
            since=0
            s+=1
            continue
        before=s
        p=truth[q].get(s)
        if p is not None and p.span<=n-s:
            # Packet is indivisible. No scheduled switch until EOF.
            result=2 if p.ok else 3
            f.observe(q,s,result,p if p.ok else None)
            if p.ok and s>=H:
                received.add(p.uid)
                ids.add(p.mmsi)
                per[q]+=1
            s+=p.span
            since+=p.span
        else:
            f.observe(q,s,1)
            s+=1
            since+=1
        last_heard[q]=s-1
        if explore_target==q:
            explore_left-=s-before
            if explore_left<=0:
                explore_target=None
                actions=None
    return len(received),len(ids),tune,per[0],per[1]

def oracle(truth,frames):
    """Known full schedule, same one-slot switch and whole-packet cost.
    Count evaluation packets only, optimize over the common warm-up too."""
    n=frames*H
    w=[[0]*n for _ in range(2)]
    spans=[[1]*n for _ in range(2)]
    for q in range(2):
        for s,p in truth[q].items():
            if s>=H and p.ok:
                w[q][s]=1
                spans[q][s]=p.span
    _,v=plan(*w,spans=spans)
    return v[0]

def tests():
    assert plan([1]*9,[0]*9)[1][0]==9
    assert plan([1,0,0],[0,0,1])[1][0]==2
    assert plan([1,0],[0,1])[1][0]==1
    assert plan([1],[1])[1][0]==1
    assert plan([1,0,1,0,0],[0,0,1,1,1])[1][0]==4
    a,v=plan([1,0,0,1],[0,0,2,0],spans=([1]*4,[1,1,2,1]))
    assert v[0]==3 and a[1][2]==2 # whole two-slot block, one reward
    f=Forecast()
    p=Packet(1,123,2249,0,1,True,H,6749)
    f.observe(0,2249,2,p)
    w,_=f.predict(2250,4500)
    assert w[0][2249]==950 and w[0][4499]==950
    assert f.observed[1][2249]==0
    f.observe(1,2249,3)
    assert (1,123) not in f.res
    f.observe(0,4499,2,Packet(2,456,4499,0,1,True,H,8999))
    f.observe(0,4499,2,Packet(3,123,4499,0,1,True))
    assert (0,456) in f.res and (0,123) not in f.res
    f.observe(1,1,1)
    assert f.observed[1][1]==1 and f.observed[1][2]==0
    truth=generate(42,3,.5,.5)
    got,_,switch,ca,cb=simulate(truth,3,"auto")
    assert ca>0 and cb>0 and got>H//4 and switch<2*H//2
    print("Causal simulator: exploration progress under load, arithmetic, indivisible block, normalized recurrence/cancellation, unknown/quiet/garbled OK")

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--seeds",type=int,default=3)
    parser.add_argument("--frames",type=int,default=4,help="including one warm-up frame")
    parser.add_argument("--full",action="store_true",help="20 seeds, 30 min after warm-up, six loads plus asymmetry")
    parser.add_argument("--csv",type=Path)
    opt=parser.parse_args()
    tests()
    seeds,frames=(20,31) if opt.full else (opt.seeds,opt.frames)
    assert seeds>0 and frames>1
    cases=[(.05,.05),(.2,.2),(.5,.5),(.1,.5)]
    if opt.full:
        cases=[(l,l) for l in (.05,.1,.2,.3,.5,.8)]+[(.1,.5),(.5,.1)]
    rows=[]
    for la,lb in cases:
        for seed in range(seeds):
            truth=generate(seed,frames,la,lb)
            ref=sum(p.ok for q in truth for s,p in q.items() if s>=H)
            top=oracle(truth,frames)
            assert top<=ref
            for mode in ("A","B","scan","auto"):
                got,ids,switch,ca,cb=simulate(truth,frames,mode)
                assert got<=top and got==ca+cb
                rows.append(dict(load_a=la,load_b=lb,seed=seed,mode=mode,packets=got,
                    unique_mmsi=ids,switch_slots=switch,received_a=ca,received_b=cb,oracle=top,reference=ref))
        subset=[r for r in rows if r["load_a"]==la and r["load_b"]==lb]
        print(f"load {la:.0%}/{lb:.0%}: "+", ".join(
            f"{m}={sum(r['packets'] for r in subset if r['mode']==m)/max(1,sum(r['reference'] for r in subset if r['mode']==m)):.2%}"
            for m in ("A","B","scan","auto"))+
            f", oracle={sum(r['oracle'] for r in subset if r['mode']=='A')/max(1,sum(r['reference'] for r in subset if r['mode']=='A')):.2%}",flush=True)
    if opt.csv:
        opt.csv.parent.mkdir(parents=True,exist_ok=True)
        with opt.csv.open("w",newline="") as out:
            w=csv.DictWriter(out,fieldnames=rows[0]);w.writeheader();w.writerows(rows)

if __name__=="__main__":
    main()
