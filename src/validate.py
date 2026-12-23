from check import *
r.seed(7085)
fonts=['liberation/LiberationSans-Regular','liberation/LiberationSans-Bold','liberation/LiberationMono-Regular','dejavu/DejaVuSans','artifacts/carlito/Carlito_400Regular','artifacts/roboto/Roboto_400Regular','artifacts/dm-sans/DMSans_400Regular','open-sans/OpenSans-Regular','artifacts/inter/Inter_400Regular','dejavu/DejaVuSansMono','liberation/LiberationSerif-Regular','noto/NotoSans-Regular']
for size in [12,14,16,18,20,22,24,28,32]:
    ok=bad=skip=0
    errs=[]
    for ff in fonts:
        f=ImageFont.truetype('/usr/share/fonts/truetype/'+ff+'.ttf',size)
        for j in range(60):
            s=r.choice(['','-'])+r.choice(['0','0','0',str(r.randrange(1,100))])+'.'+str(r.randrange(10000)).zfill(4)
            a=screen(s,f,*r.choice([('white','black'),('black','white'),('lime','#0a1322'),('red','black')]),binary=j%5==0)
            p=read(a,4)
            if p==s: ok+=1
            elif p==None:skip+=1
            else:bad+=1;errs.append((ff.split('/')[-1],s,p))
    print(size,ok,skip,bad,errs[:6],flush=True)
