"""Same letter height and same line for the French pull button labels (Kakao drew them 27, 29 and 34 px high).
Usage: gacha_layout_fr.py <vanilla bundle.zip> <out dir> <cdn/en dir>. Run after atlas_fr.py."""
import sys,os,zlib,zipfile,glob,copy
import atlas_fr as T
M=T.M;bundle,out,cdn=sys.argv[1:4];HEIGHT,MIDDLE=28,-19.5
A={f['n']:f for f in M.A(zlib.decompressobj(-15).decompress(open(out+'/production_bundle_15_6a600623598ffa689d83f37bd9c1399dc38209','rb').read())).v()}
im=M.sheet(bundle,'94/f4cb69')
def ink(k):
    """x0,x1 of the text and top,bottom of its first capital, in layout units"""
    f=A['scene/general/sprite_sheet_en/bitmap_text-assets/'+k];s=im.crop((f['x'],f['y'],f['x']+f['w'],f['y']+f['h']))
    if f.get('r'):s=s.rotate(90,expand=True)
    a=s.getchannel('A').point(lambda v:255 if v>140 else 0);b=a.getbbox();c=a.crop((0,0,b[0]+(b[3]-b[1])//2-3,a.size[1])).getbbox();x,y=-f.get('fx',0),-f.get('fy',0)
    return x+b[0],x+b[2],y+c[1],y+c[3]
def load(name):
    for z in sorted(glob.glob(cdn+'/**/*.zip',recursive=True),reverse=True):
        try:return M.A(zlib.decompressobj(-15).decompress(zipfile.ZipFile(z).read(name))).v()
        except KeyError:pass
def save(name,v):
    raw=T.E().v(v);assert M.A(raw).v()==v
    c=zlib.compressobj(9,zlib.DEFLATED,-15);open(out+'/'+name.replace('/','_'),'wb').write(c.compress(raw)+c.flush())
def put(c,k,h,mid,cx=None,left=None):
    x0,x1,t,b=ink(k);s=h/(b-t)
    for f in c['frames']:
        if not f:continue
        f['matrix']=dict(f['matrix'],a=s,d=s,tx=float(round(left-x0*s if cx is None else cx-(x0+x1)/2*s)),ty=float(round(mid-(t+b)/2*s)))
    print(k,'cap',b-t,'scale',round(s,3),'width',round((x1-x0)*s),c['frames'][0] and c['frames'][0]['matrix'])
# The game places the 10-pull button higher than its neighbours; measured on screen: its label goes 7 lower.
LOWER={'container/draw_ten_times_button':7}
main='production/upload/2f/69fde17f7d450507035e1836c95b670515996a';v=load(main)
for l in v['layouts']:
    for c in l['children']['bitmaps']:
        k=c['attributes'].get('path','').split('/')[-1]
        if k in('gacha_draw_once_normal','gacha_draw_ten_times_normal','gacha_once_per_day'):print(l['id'],end=' ');put(c,k,HEIGHT,MIDDLE+LOWER.get(l['id'],0),cx=0)
save(main,v)
res='production/upload/06/be849beeda1210d270dcc2e4c37a96954df889';v=load(res)
# "Tirer encore" + "Tirer une fois" is redundant and the prefix is tiny: hide it, centre the label like the others.
for l in v['layouts']:
    if l['id'] not in('layout/button/draw_ten_times_button','layout/button/draw_once_button'):continue
    for c in l['children']['bitmaps']:
        k=c['attributes'].get('path','').split('/')[-1]
        if k=='gacha_draw_again_prefix':c['frames'][0]['alpha']=0
        if k in('gacha_draw_ten_times_normal','gacha_draw_once_normal'):print(l['id'],end=' ');put(c,k,HEIGHT,-19,cx=0)
save(res,v)
