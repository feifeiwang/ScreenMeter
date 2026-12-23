import ctypes as ct, numpy as np, random as r, time
from PIL import Image, ImageFont,ImageDraw
from train import seg
r.seed(5)
class Read(ct.Structure):
    _fields_=[('value',ct.c_double),('dp',ct.c_int),('digits',ct.c_int),('score',ct.c_float),('raw',ct.c_char*24)]
lib=ct.CDLL('./libmeter.so')
def read(a,dp=-1):
    h,w,_=a.shape
    res=Read()
    ok=lib.readScreen(ct.c_void_p(a.ctypes.data),w,h,dp,ct.byref(res))
    return res.raw.decode() if ok else None
def screen(s,font,fg='black',bg='white',binary=False):
    im=Image.new('RGBA',(260,100),bg)
    dr=ImageDraw.Draw(im)
    if binary:dr.fontmode='1'
    dr.text((5,3),s,font=font,fill=fg)
    return np.asarray(im.crop((0,0,round(dr.textlength(s,font=font))+12,font.size+12))).copy()
if __name__=='__main__':
    started=time.time()
    for name in ['liberation/LiberationSans-Regular','liberation/LiberationSans-Bold','liberation/LiberationMono-Regular','dejavu/DejaVuSans','artifacts/carlito/Carlito_400Regular','artifacts/roboto/Roboto_400Regular','artifacts/dm-sans/DMSans_400Regular','noto/NotoSans-Regular','artifacts/inter/Inter_400Regular','segment']:
        for size in [12,14,16,20,26,34]:
            ok=bad=skip=0
            err=[]
            for j in range(50):
                s=r.choice(['','-','+'])+str(r.randrange(1000))+'.'+str(r.randrange(100,1000))
                if name=='segment':
                    s=s.lstrip('+-')
                    t=size//10+1
                    a=np.zeros((size+8,(size*2//3+3)*len(s)+4,4),dtype=np.uint8)
                    for i,d in enumerate(s):
                        x=3+i*(size*2//3+3)
                        if d=='.':a[size+4-t:size+4,x:x+t,1]=255
                        else:a[4:-4,x:x+size*2//3,1]=seg(int(d),size*2//3,size,t,1)
                else:a=screen(s,ImageFont.truetype('/usr/share/fonts/truetype/'+name+'.ttf',size),*r.choice([('white','black'),('black','white'),('lime','#0a1322'),('red','black')]),binary=j%4==0)
                p=read(a)
                if p==s:ok+=1
                elif p==None:skip+=1
                else:
                    bad+=1
                    if len(err)<3:err.append((s,p))
            print(name.split('/')[1][:14] if name!='segment' else name,size,ok,skip,bad,err,flush=True)
    print('seconds',time.time()-started)
