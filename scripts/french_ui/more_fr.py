"""Every other official French picture. Usage: more_fr.py <vanilla bundle.zip> <out dir> <cdn/en dir> <0.0.27 bundle.zip> <DarkModeUI.zip> [canary]
Run after atlas_fr.py and gacha_layout_fr.py."""
import sys,os,zlib,zipfile,glob,io
import atlas_fr as T
from PIL import Image
M=T.M;bundle,out,cdn,old,dark=sys.argv[1:6];canary='canary' in sys.argv
ZS=[zipfile.ZipFile(z) for z in sorted(glob.glob(cdn+'/**/*.zip',recursive=True),reverse=True)]
def raw(name):
    if '/bundle/' in name:return zipfile.ZipFile(bundle).read(name)
    for z in ZS:
        try:return z.read(name)
        except KeyError:pass
    raise KeyError(name)
def load(name):return M.A(zlib.decompressobj(-15).decompress(raw(name))).v()
def write(name,b):open(out+'/'+name.replace('/','_'),'wb').write(b)
def save(name,v):
    r=T.E().v(v);assert M.A(r).v()==v
    c=zlib.compressobj(9,zlib.DEFLATED,-15);write(name,c.compress(r)+c.flush())
def img(b):return Image.open(io.BytesIO(b'\x89PNG'+b[4:])).convert('RGBA')
def size(f):
    w,h=(f['h'],f['w']) if f.get('r') else (f['w'],f['h']);return f.get('fw',w),f.get('fh',h)
def repoint(name,pairs):
    a=load(name);N={f['n']:f for f in a}
    for e,g in pairs:
        assert size(N[e])==size(N[g]),e
        a[a.index(N[e])]={k:(e if k=='n' else v) for k,v in N[g].items()};print('French:',e)
    save(name,a)
# 1. battle and result screens, bond effect. (level_up_fr is Japanese: left in English.)
repoint('production/android_upload/19/722166c96272eb26217732327db9130a8c4dc5',[('battle/common/layer1/hud/stuck_reset_button_en','battle/common/layer1/hud/stuck_reset_button_fr')])
q='scene/quest_result/sprite_sheet-assets/'
repoint('production/android_upload/d7/0d535b8479148ae7404b2be98c58024148741d',[(q+k+'_en',q+k+'_fr') for k in('rank_up01','rank_up_label')])
k='scene/general/animation/.gen/effect_kizuna_max_%s/c'
repoint('production/bundle/94/c238c788d5557f9ba757cf60f3f280c4650ded',[(k%'en',k%'fr')])
# 2. "NEXT" on the home screen: use the localized tag of the same size.
n='production/upload/17/ff9a213fe874554b38ac9cddbe3c46faa7b7d3';v=load(n);d=0
for l in v['layouts']:
    for c in l['children']['bitmaps']:
        if c['attributes'].get('path','').endswith('/home_stage_node_next'):c['attributes']['path']='scene/general/sprite_sheet/vector_icon_color-assets/stage_node_next';d+=1
assert d==1;save(n,v)
# 3. tutorial videos: French sheet under the English and unsuffixed names (same frames, same sizes).
MV={ # video: (atlas,png) for fr, en, plain
'tap':('25/2fa2caaf94c0f437508548fa67fb94719ac8ec','fd/275f0fcdab8de95271fc12d5a5fa5607027a11','2f/13139675c0b5698f17a538f47292e86dabe931','d6/000723902ecdc3827284e1be76935fddd2e8f5','9a/12fca511f0f216ee2d9d5817590d843ba4648f','ad/ae06539c31d556575e347d0a480544202a391e'),
'gauge':('d1/2ab4d526ecc2f0b58ecdbc2829e0b884ee2d72','a3/272ea659fdb03e2aa34f4b413d129126fc2971','e1/2c047a5960b462817a89d055e9797a1f665296','9b/1cfa092783c3ebca49fc4fecf990b70d119bb1','99/84ba87a791702c82cb5f5212df93f1695ea556','1c/be288146e864f9b5f5c81364d7fd66d5f28234'),
'dash':('f2/a330bf3ada9eed5e80be62357191d56c52bbd8','0c/3d6c049bd6b8ebeca6efd91827320e7f0e9efe','0f/bfeae99eb948db17e2cf4f03bf24a7961d537a','ca/e8ec920a94af845cd80aa730e6d13e508006db','84/5326e9c732f9f76582090380f9013769155d34','5b/d748b17a9260e535f5eab9d4b426ccb1ccc91c'),
'powerflip':('59/731f53986f8b36496892ae2be7c12758a093e7','28/5674941c4a8a73c5928f0cb73bfaea6cb78d71','00/5cd7935b6ec3f5560e1c381892e00d087f416d','22/cdc1526e72395241d1e0c8d7dd2604e089e584','8c/8722e6f883b7fb170ac114bb668a289de20d1a','8f/0b8bd575c7b9e49b2660bdb4e3d686a9ce5c54'),
'weakpoint':('02/16b0b7b927b57f6176f0ffe4043434ba85c37a','f7/1c96ed51a1098f0e62bd1dd308de682a4bf57d','6b/2fb1a47240d7703aeb33d9c6305189ad96879d','51/39db86ab2ada678f10d7d157f1b557d662cac6','14/a93424ebfcb482461895c75b7c0a4e61b1a6cc','94/aa7284ebc94e2c1d5df43b8f3307c475ae0cfe')}
A='production/android_upload/'
for m,(fa,fp,ea,ep,pa,pp) in MV.items():
    F=load(A+fa);png=raw(A+fp)
    for a,p,s in((ea,ep,'_en'),(pa,pp,'')):
        w={f['n']:size(f) for f in load(A+a)};new=[dict(f,n=f['n'].replace(f'/{m}_fr/',f'/{m}{s}/')) for f in F]
        assert {f['n']:size(f) for f in new}==w,m
        save(A+a,new);write(A+p,png)
    print('French video:',m)
# 4. pictures that are French only in the 0.0.27 app. DarkModeUI.zip owns every sheet that stays loaded, so these go in a
#    separate mod: dark mode's own small sheet (sprite_sheet_minimal) plus the six pictures. Only for dark mode ON.
#    (The title-screen particle sheet was tried: it is unloaded after the title and the game hangs.)
SM,SP='production/bundle/1d/e643f37b652794339c07f4101f9e47405a80a3','production/bundle/92/8b9a8d8563727935e6509882936fb24e618069'
DARK=zipfile.ZipFile(dark)
LG='production/bundle/15/6a600623598ffa689d83f37bd9c1399dc38209'
v='scene/general/sprite_sheet_%s/vector_icon_color-assets/'
want=['additional_reward_label','already_have_equipment_item_icon','already_join_team_icon','campaign_item_rate_2_0','campaign_item_rate_3_0','campaign_item_rate_5_0']
oa={f['n']:f for f in M.atlas(old,'15/6a6006')};oi=M.sheet(old,'94/f4cb69');small=load(SM);si=img(DARK.read(SP));six={}
def write(name,b):six[name]=b
big=M.A(zlib.decompressobj(-15).decompress(open(out+'/'+LG.replace('/','_'),'rb').read())).v();B={f['n']:f for f in big}
def cut(im,f):
    s=im.crop((f['x'],f['y'],f['x']+f['w'],f['y']+f['h']));return s.rotate(90,expand=True) if f.get('r') else s
jobs=[(v%'en'+k,cut(oi,oa[v%'fr'+k]),oa[v%'fr'+k]) for k in want]
if canary:
    t='scene/general/sprite_sheet_en/bitmap_text-assets/top_quest';jobs.append((t,cut(M.sheet(bundle,'94/f4cb69'),B[t]),B[t]))
W=si.size[0];x=2;y=si.size[1]+2;rh=0;pos=[]
for n,s,f in jobs:
    if x+s.size[0]+2>W:x=2;y+=rh+4;rh=0
    pos.append((x,y));x+=s.size[0]+4;rh=max(rh,s.size[1])
C=Image.new('RGBA',(W,y+rh+2));C.paste(si,(0,0))
for (n,s,f),(x,y) in zip(jobs,pos):
    # fill the white corners Kakao left around the reward pills
    if 'campaign_item' in n:
        ref=cut(M.sheet(bundle,'94/f4cb69'),{g['n']:g for g in M.atlas(bundle,'15/6a6006')}[n]);assert ref.size==s.size;s.putalpha(ref.getchannel('A'))
    assert size(f)==size(B[n]),n
    C.paste(s,(x,y));e=dict(n=n,w=s.size[0],h=s.size[1],x=x,y=y)
    if 'fw' in f:e.update({k:f[k] for k in('fx','fy','fw','fh')})
    small.append(e);print('0.0.27 picture:',n.split('/')[-1])
names={n for n,_,_ in jobs}
save(SM,small);save(LG,[f for f in big if f['n'] not in names])
o=io.BytesIO();C.save(o,'PNG',optimize=True);p=o.getvalue();write(SP,b'\x89png'+p[4:]);print('small sheet',si.size,'->',C.size)
with zipfile.ZipFile('FrancaisUI-6images-sombre.zip','w',zipfile.ZIP_DEFLATED) as z:
    for n,b in six.items():z.writestr(n,b)
print('separate mod:',list(six))
