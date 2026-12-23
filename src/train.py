# Build the embedded classifier from synthetic digit images. No fonts are redistributed.
import numpy as np, random as r, glob, os
from PIL import Image,ImageFont, ImageDraw
from sklearn.neural_network import MLPClassifier
from functools import lru_cache
r.seed(47)
np.random.seed(47)
@lru_cache(None)
def mat(n,m):
    a=np.arange(n)[None,:]; b=np.arange(m)[:,None]*n/m
    return np.maximum(0,np.minimum(a+1,b+n/m)-np.maximum(a,b))*m/n
def normalize(a):
    y,x=np.nonzero(a)
    if not len(y):return None
    b=a[y.min():y.max()+1,x.min():x.max()+1]
    h,w=b.shape
    if h<6 or w>h*1.2:return None
    return np.r_[(mat(h,14)@b@mat(w,10).T).flatten(),[w/h]*4]
def seg(d,w,h,t,g,slant=0):
    im=Image.new('L',(w,h))
    dr=ImageDraw.Draw(im)
    mid=(h-t)//2
    for s,(x,y,X,Y) in enumerate([(g+t//2,0,w-1-g-t//2,t-1),(w-t,g+t//2,w-1,mid+t//2-1-g),(w-t,mid+t//2+g,w-1,h-1-g-t//2),(g+t//2,h-t,w-1-g-t//2,h-1),(0,mid+t//2+g,t-1,h-1-g-t//2),(0,g+t//2,t-1,mid+t//2-1-g),(g+t//2,mid,w-1-g-t//2,mid+t-1)]):
        if ('abcdef','bc','abdeg','abcdg','bcfg','acdfg','acdefg','abc','abcdefg','abcdfg')[d].find(chr(97+s))>=0 and X>=x and Y>=y: dr.rectangle((x,y,X,Y),fill=255)
    if slant:im=im.transform((w+int(slant*h)+2,h),Image.Transform.AFFINE,(1,slant,-slant*h,0,1,0),Image.Resampling.BILINEAR)
    return np.asarray(im)
def generate():
    globs=['truetype/liberation/*.ttf','truetype/dejavu/DejaVu*.ttf','truetype/noto/NotoSans-*.ttf','truetype/artifacts/carlito/*.ttf','truetype/artifacts/roboto/*.ttf','truetype/artifacts/dm-mono/*.ttf','truetype/artifacts/inter/*.ttf','truetype/artifacts/lato/*.ttf','truetype/artifacts/ibm-plex-sans/*.ttf','opentype/urw-base35/Nimbus*.otf','opentype/noto/NotoSansCJK-Regular.ttc','opentype/noto/NotoSerifCJK-Regular.ttc']
    files=sorted([p for g in globs for p in glob.glob('/usr/share/fonts/'+g) if not any(k in p for k in ['Italic','Oblique','BoldIt','Math','Light','Condensed','-It.'])])
    print(len(files),flush=True)
    X=[];Y=[]
    for p in files:
        for size in [10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,28,30,32,34,38,42,48,58,69]:
            f=ImageFont.truetype(p,size)
            for d in range(10):
                for q in range(5):
                    m=f.getmask(str(d),mode='1' if q==0 else 'L',start=(r.random(),0))
                    a=np.array(m).reshape(m.size[::-1])
                    z=normalize(a>r.choice([60,85,105,120,135,150,170,185]))
                    if z is not None:X.append(z);Y.append(d)
    for _ in range(750):
        h=r.randint(10,65); w=round(h*r.uniform(.40,.74))
        t=max(1,round(h*r.uniform(.055,.15))); g=r.randrange(0,max(2,t//2+1));slant=r.choice([0,0,.05,.09,.12])
        if w<=t+2*g+1:continue
        for d in range(10):
            z=normalize(seg(d,w,h,t,g,slant)>110)
            if z is not None:X.append(z);Y.append(d)
    return np.float32(X),np.array(Y)
if __name__=='__main__':
    X,Y=generate()
    print(X.shape,flush=True)
    model=MLPClassifier((64,),batch_size=256,max_iter=75,random_state=4,learning_rate_init=.003,alpha=.012,tol=.00001,early_stopping=True,n_iter_no_change=9).fit(X,Y)
    print(model.score(X,Y),model.n_iter_)
    with open('weights.h','w') as f:
        for i,(W,b) in enumerate(zip(model.coefs_,model.intercepts_)):
            v=np.vstack((W,b)).T
            scale=126/abs(v).max()
            f.write('#define SCALE%d %.9ff\n'%(i,scale))
            a=np.round(v*scale).astype(int)
            f.write('static const signed char W%d[%d][%d]={\n'%(i,*a.shape))
            for row in a:f.write('{'+','.join(map(str,row))+'},\n')
            f.write('};\n')
