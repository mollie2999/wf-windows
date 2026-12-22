"""Points the English names of the UI sprite sheet at the French pictures in the same sheet.
Usage: atlas_fr.py <vanilla bundle.zip> <out dir>. Only the lookup table changes, so DarkModeUI.zip still works."""
import sys,os,zlib,struct,json,re
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import atlas_amf as M
bundle,out=sys.argv[1:3]
H={'15/6a6006':'production/bundle/15/6a600623598ffa689d83f37bd9c1399dc38209'}
def u29(n):
    n&=0x1fffffff
    if n<0x80:return bytes([n])
    if n<0x4000:return bytes([n>>7|128,n&127])
    if n<0x200000:return bytes([n>>14|128,n>>7&127|128,n&127])
    return bytes([n>>22|128,n>>15&127|128,n>>8&127|128,n&255])
# Kakao's French "wide" pull labels are still English: use the normal French ones.
_b='scene/general/sprite_sheet_%s/bitmap_text-assets/gacha_draw_%s_normal'
WIDE={_b%('en',k)+'_wide':_b%('fr',k) for k in('once','ten_times')}
class E:
    def __init__(s):s.t={};s.tr=False
    def st(s,x):
        if x=='':return b'\1'
        if x in s.t:return u29(s.t[x]<<1)
        s.t[x]=len(s.t);b=x.encode();return u29(len(b)<<1|1)+b
    def v(s,x):
        if x is True:return b'\3'
        if x is False:return b'\2'
        if x is None:return b'\1'
        if isinstance(x,int):return b'\4'+u29(x)
        if isinstance(x,float):return b'\5'+struct.pack('>d',x)
        if isinstance(x,str):return b'\6'+s.st(x)
        if isinstance(x,list):return b'\x09'+u29(len(x)<<1|1)+b'\1'+b''.join(map(s.v,x))
        h=b'\x0a'+(b'\1' if s.tr else b'\x0b\1');s.tr=True
        return h+b''.join(s.st(k)+s.v(y) for k,y in x.items())+b'\1'
def main():
    os.makedirs(out,exist_ok=True)
    for h,name in H.items():
        a=M.atlas(bundle,h);N={f['n']:f for f in a};im=M.sheet(bundle,'94/f4cb69')
        def px(f):return im.crop((f['x'],f['y'],f['x']+f['w'],f['y']+f['h'])).tobytes(),bool(f.get('r'))
        def size(f):
            w,h=(f['h'],f['w']) if f.get('r') else (f['w'],f['h']);return f.get('fw',w),f.get('fh',h)
        new=[];ch=[];fit=[]
        for f in a:
            g=N.get(f['n'].replace('/sprite_sheet_en/','/sprite_sheet_fr/')) if '/sprite_sheet_en/' in f['n'] else None
            if f['n'] in WIDE:g=N[WIDE[f['n']]]
            if g and px(g)!=px(f):
                q={k:(f['n'] if k=='n' else v) for k,v in g.items()};ew,eh=size(f);gw,gh=size(g)
                if (ew,eh)!=(gw,gh):  # layouts place it by the English size: keep that size, centre the French picture in it
                    q.update(fx=g.get('fx',0)-(ew-gw)//2,fy=g.get('fy',0)-(eh-gh)//2,fw=ew,fh=eh);fit.append(f['n'].split('/')[-1])
                new.append(q);ch.append(f['n'])
            else:new.append(f)
        raw=E().v(new);assert M.A(raw).v()==new
        assert [f['n'] for f in new]==[f['n'] for f in a]
        c=zlib.compressobj(9,zlib.DEFLATED,-15);d=c.compress(raw)+c.flush()
        open(os.path.join(out,name.replace('/','_')),'wb').write(d)
        print(name,'entries',len(a),'switched to French',len(ch),'re-centred',len(fit),fit)
if __name__=='__main__':main()
