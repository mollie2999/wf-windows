"""French title for the page behind "Bases de W.F. avec Stella" (scene/comic/sprite_sheet). No official French version of this
large title is known, so the chalk drawing of the official French menu banner is enlarged onto the title's own board.
Usage: stella_fr.py <vanilla bundle.zip> <out dir> <cdn/en dir>"""
import sys,os,io,zipfile,glob
import numpy as np
import atlas_amf as M
from PIL import Image,ImageFilter
bundle,out,cdn=sys.argv[1:4]
PNG='production/upload/9a/777416dc9'
def find():
    for z in sorted(glob.glob(cdn+'/**/*.zip',recursive=True),reverse=True):
        Z=zipfile.ZipFile(z)
        for n in Z.namelist():
            if n.startswith(PNG):return n,Z.read(n)
name,b=find();sheet=Image.open(io.BytesIO(b'\x89PNG'+b[4:]));assert sheet.size==(674,2350) and sheet.mode=='RGBA'
box=(1,1261,512,2349);logo=np.array(sheet.crop(box).rotate(90,expand=True)).astype(float)
f=[x for x in M.atlas(bundle,'15/6a6006') if x['n'].endswith('_fr/special_button-assets/menu_comic_help')][0]
ban=M.sheet(bundle,'94/f4cb69').crop((f['x'],f['y'],f['x']+f['w'],f['y']+f['h'])).convert('RGB')
# 1. wipe the English chalk: anything in the writing area that is not board green
H,W=logo.shape[:2];Y,X=np.mgrid[:H,:W]
area=(Y>78)&(((Y<225)&(X>=250)&(X<759))|((Y>=225)&(Y<354)&(X>=276)&(X<np.where(Y<285,764,780))&~((Y>338)&(X<334))))
g=np.median(logo[area][:,:3],axis=0);d=np.abs(logo[...,:3]-g).max(-1)
ink=np.array(Image.fromarray(((area&(d>10))*255).astype('uint8')).filter(ImageFilter.MaxFilter(5)))>0
ink&=area;logo[ink,:3]=g+np.random.default_rng(1).normal(0,1,(int(ink.sum()),1))
# 2. lift the French chalk off its board (colour + opacity), enlarge, place
s=1.66;c=ban.crop((359,28,657,178));c=np.array(c.resize((round(c.width*s*2),round(c.height*s*2)),Image.LANCZOS)).astype(float)
bg=np.median(c.reshape(-1,3),axis=0);dist=np.abs(c-bg).max(-1);a=np.clip((dist-14)/70,0,1)
col=np.clip(bg+(c-bg)/np.maximum(a,.35)[...,None]*np.where(a<1,1,1)[...,None],0,255);col=np.where((a>=1)[...,None],c,np.minimum(col,255))
im=Image.fromarray(np.dstack([col,a*255]).astype('uint8'),'RGBA');im=im.resize((im.width//2,im.height//2),Image.LANCZOS)
L=Image.fromarray(np.clip(logo,0,255).astype('uint8'),'RGBA');L.alpha_composite(im,(523-im.width//2,87))
if len(sys.argv)>4:L.save(sys.argv[4])
sheet.paste(L.rotate(-90,expand=True),box[:2]);o=io.BytesIO();sheet.save(o,'PNG',optimize=True)
open(out+'/'+name.replace('/','_'),'wb').write(b'\x89png'+o.getvalue()[4:]);print('Stella title:',name,len(b),'->',len(o.getvalue()))
