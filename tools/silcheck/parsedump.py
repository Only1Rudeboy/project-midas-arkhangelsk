import sys, math, re
def parse(fn):
    dls=[]; cur=None; groups=[]
    for ln in open(fn):
        t=ln.split()
        if not t: continue
        if t[0]=='GROUP': groups.append((float(t[1]),float(t[2]),float(t[3]),int(t[7])))
        if t[0]=='DL':
            cur={'v':[],'mtx':[],'nv':int(t[4]),'grp':groups[-1] if groups else None}; dls.append(cur)
        elif t[0]=='V' and cur is not None: cur['v'].append(tuple(int(x) for x in t[1:4]))
        elif t[0].startswith('G') and cur is not None and t[1][:2]=='01':
            cur['mtx'].append((int(t[2],16)&0xffffff)//64)
    return dls
if __name__=='__main__':
    for i,d in enumerate(parse(sys.argv[1])):
        v=d['v']
        if not v: continue
        xs=[p[0] for p in v]; ys=[p[1] for p in v]; zs=[p[2] for p in v]
        print(i,'nv',len(v),'mtx',sorted(set(d['mtx'])),'x',min(xs),max(xs),'y',min(ys),max(ys),'z',min(zs),max(zs))
