import re,glob,json
B=json.load(open('/workspace/ge/lang_v2/v10_extract.json'))['banks']
num={n.upper():v['bank'] for n,v in B.items()}
use={}
for f in glob.glob('/workspace/train_wt/assets/obseg/setup/**/*.c',recursive=True):
    s=open(f,errors='replace').read()
    for m in re.finditer(r'text_print_(bottom|top)\(\s*0x([0-9a-fA-F]{4})\s*\)',s):
        v=int(m.group(2),16); v=((v&0xff)<<8)|(v>>8)
        use.setdefault(v,set()).add(m.group(1))
    for m in re.finditer(r'TextPrint(Bottom|Top)\(\s*getStringID\(\s*(\w+)\s*,\s*(\w+)\s*\)',s):
        bk=num.get(m.group(2)); 
        if bk is None: continue
        v=(bk<<10)+int(m.group(3),0); use.setdefault(v,set()).add(m.group(1).lower())
inv={v['bank']:n for n,v in B.items()}
out={'%s.%d'%(inv[k>>10],k&0x3ff):sorted(v) for k,v in use.items() if (k>>10) in inv}
json.dump(out,open('/workspace/ge/lang_v2/setup_text_use.json','w'),indent=0,sort_keys=True)
import collections
print(len(out), collections.Counter(tuple(v) for v in out.values()))
print({k:v for k,v in out.items() if k.startswith(('Lstat','Lcrad','Ltra'))})
