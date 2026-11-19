import pickle, numpy as np, collections, sys, kit as K
from pathlib import Path
D = pickle.load(open(Path(__file__).with_name('build')/'bunker3.pkl', 'rb'))
S = collections.defaultdict(list); byroom = {}
for k, inf in D['infos'].items():
    rs = collections.defaultdict(list)
    for t in inf['mesh'].t:
        tex = K.tex_of(t['st'])
        for v in t['v']: S[tex].append(v[5]); rs[tex].append(v[5])
    byroom[k] = {tx: int(np.mean(v)) for tx, v in rs.items() if tx in (901, 315, 257, 296, 723, 719)}
print({k: (int(np.mean(v)), int(np.percentile(v, 10)), int(np.percentile(v, 90))) for k, v in S.items() if k in (901, 315, 257, 296, 295, 723, 719, 1137, 1164)})
if len(sys.argv) > 1:
    for k, v in byroom.items(): print(k, v)
