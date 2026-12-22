"""Extracts the tutorial tables (French, unsuffixed, English) that build.js merges.
Usage: extract_tutorial.py <short archive .zip> <work dir>/build/tut"""
import sys,os,json,zipfile
archive,out=sys.argv[1:3];os.makedirs(out,exist_ok=True)
# name, then the start of the hashed path for: _fr, no suffix, _en
H={}
for l in '''bs1 e1/70672 6d/f77f66 25/1bb66e
bs2 10/d4e48 72/2a01a4 a4/ce7cc2
ch1 52/6864f ea/c9f397 c0/439931
ch2 bd/8a0be 13/815e28 26/155ea0
ch3 d7/84649 aa/ad5318 90/ad4951
ch4 44/b989b c9/dcb672 53/42aedd
ch5 8c/18aec d4/fac51d 23/acc821
character_text 17/823f8 25/859db1 32/3592f4
short_prologue 18/98653 dd/1ee2a9 73/83c775
score_bonus 2e/29374 fa/b5db0d 0a/acbc9c
tutorial_quest 69/620e2 78/941889 1c/ebf3de
talky e9/6fcd5 6c/fc6f3c 39/4037a6
action_skill e9/d2066 bb/c35678 31/128f01'''.split('\n'):
    n,*h=l.split(); H[n]=h
z=zipfile.ZipFile(archive);N=z.namelist();M={}
for n,hs in H.items():
    M[n]={}
    for v,h in zip(('fr','plain','en'),hs):
        m=[x for x in N if x.startswith('production/android_upload/'+h)];assert len(m)==1,(n,v,m)
        open(f'{out}/{n}.{v}','wb').write(z.read(m[0]));M[n][v]=m[0]
json.dump(M,open(out+'/map.json','w'),indent=1)
