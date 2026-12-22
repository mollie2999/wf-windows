"""Reads the game's sprite sheet tables (raw-deflate AMF3) and pictures from a zip."""
import zipfile,zlib,struct,io,json,os,re
from PIL import Image,ImageChops
Image.MAX_IMAGE_PIXELS=None
class A:
    def __init__(s,b): s.b=b;s.p=0;s.S=[];s.O=[];s.T=[]
    def u29(s):
        v=0
        for i in range(4):
            c=s.b[s.p];s.p+=1
            if i==3: return v<<8|c
            v=v<<7|c&127
            if c<128:return v
    def st(s):
        r=s.u29()
        if not r&1:return s.S[r>>1]
        n=r>>1;t=s.b[s.p:s.p+n].decode('utf8');s.p+=n
        if t:s.S.append(t)
        return t
    def v(s):
        m=s.b[s.p];s.p+=1
        if m<4:return [None,None,False,True][m]
        if m==4:
            x=s.u29();return x-(1<<29) if x>>28 else x
        if m==5:
            x=struct.unpack('>d',s.b[s.p:s.p+8])[0];s.p+=8;return x
        if m==6:return s.st()
        r=s.u29()
        if not r&1:return s.O[r>>1]
        if m==9:
            n=r>>1;d={};s.O.append(d)
            while 1:
                k=s.st()
                if not k:break
                d[k]=s.v()
            l=[]
            for i in range(n):l.append(s.v())
            if d:d['_']=l;return d
            s.O[[i for i,o in enumerate(s.O) if o is d][0]]=l;return l
        if m==10:
            if r&3==1:t=s.T[r>>2]
            else:
                cn=s.st();t=(cn,bool(r&8),[s.st() for _ in range(r>>4)]);s.T.append(t)
            d={};s.O.append(d)
            for k in t[2]:d[k]=s.v()
            if t[1]:
                while 1:
                    k=s.st()
                    if not k:break
                    d[k]=s.v()
            return d
        raise Exception(('marker',m,s.p))
def atlas(p,h):
    z=zipfile.ZipFile(p);b=z.read([n for n in z.namelist() if h in n][0]);return A(zlib.decompressobj(-15).decompress(b)).v()
def sheet(p,h):
    z=zipfile.ZipFile(p);b=z.read([n for n in z.namelist() if h in n][0]);return Image.open(io.BytesIO(b'\x89PNG'+b[4:])).convert('RGBA')
