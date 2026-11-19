import re
def unescape(body):
    out=bytearray(); i=0
    while i<len(body):
        c=body[i]
        if c=='\\':
            n=body[i+1]
            if n in '01234567':
                j=i+1; s=''
                while j<len(body) and len(s)<3 and body[j] in '01234567': s+=body[j]; j+=1
                out.append(int(s,8)); i=j; continue
            if n=='x':
                j=i+2; s=''
                while j<len(body) and body[j] in '0123456789abcdefABCDEF': s+=body[j]; j+=1
                out.append(int(s,16)&0xff); i=j; continue
            m={'n':10,'t':9,'"':34,'\\':92,"'":39,'r':13,'0':0}
            out.append(m[n]); i+=2; continue
        out.extend(c.encode('latin-1')); i+=1
    return out.decode('latin-1')
def tokens(src):
    # yields ('str',value) / ('null',None) / ('sep',ch)
    i=0; L=len(src)
    while i<L:
        c=src[i]
        if src.startswith('/*',i): i=src.index('*/',i)+2; continue
        if src.startswith('//',i): i=src.index('\n',i); continue
        if c=='"':
            j=i+1
            while src[j]!='"':
                j+= 2 if src[j]=='\\' else 1
            yield ('str',unescape(src[i+1:j])); i=j+1; continue
        if c in '{},': yield ('sep',c); i+=1; continue
        m=re.match(r'(NULL|0)\b',src[i:])
        if m: yield ('null',None); i+=len(m.group(0)); continue
        i+=1
def parse_array(src, start):
    """parse '{ ... }' starting at index of '{' into list of str/None (string concat supported)."""
    depth=0; items=[]; cur=None; have=False
    for kind,val in tokens(src[start:]):
        if kind=='sep':
            if val=='{':
                depth+=1
                if depth>1: items.append(('sub',None))
                continue
            if val=='}':
                depth-=1
                if depth==0:
                    if have: items.append(cur)
                    return items
                continue
            if val==',' and depth==1:
                if have: items.append(cur)
                cur=None; have=False; continue
        elif depth==1:
            if kind=='str': cur=(cur or '')+val; have=True
            elif kind=='null': cur=None; have=True
    return items
def parse_pairs(src,start):
    depth=0; pairs=[]; cur=[]; s=None
    for kind,val in tokens(src[start:]):
        if kind=='sep':
            if val=='{': depth+=1; cur=[]; s=None; continue
            if val=='}':
                if depth==2:
                    if s is not None: cur.append(s)
                    pairs.append(tuple(cur))
                depth-=1
                if depth==0: return pairs
                continue
            if val==',' and depth==2:
                cur.append(s); s=None; continue
        elif kind=='str' and depth==2: s=(s or '')+val
