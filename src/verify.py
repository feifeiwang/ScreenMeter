# Simulate only the interface to the OS. Execute the actual linked x86 logic.
import os,struct,subprocess,re,pefile
from unicorn import *
from unicorn.x86_const import *
from PIL import Image,ImageFont,ImageDraw
p=pefile.PE(os.environ.get('EXE','ScreenMeter.exe'));base=p.OPTIONAL_HEADER.ImageBase
u=Uc(UC_ARCH_X86,UC_MODE_32)
u.mem_map(base,0x200000);u.mem_write(base,p.get_memory_mapped_image())
u.mem_map(0x1000000,0x600000)
st=0x11ffff0
u.reg_write(UC_X86_REG_ESP,st)
u.reg_write(UC_X86_REG_CR4,0x600)
u.reg_write(UC_X86_REG_CR0,0x11)
def word(addr):return struct.unpack('<I',u.mem_read(addr,4))[0]
def put(addr,*w):u.mem_write(addr,struct.pack('<'+'I'*len(w),*w))
def getstr(a):
    b=bytearray()
    while True:
        d=u.mem_read(a,2);a+=2
        if d==b'\x00\x00':return b.decode('utf-16-le')
        b.extend(d)
def setstr(a,t):u.mem_write(a,(t+'\0').encode('utf-16-le'))
obj=subprocess.check_output(['objdump','-t','meter.obj']).decode()
argc={k:int(v)//4 for k,v in re.findall(r'__imp__([\w]+)@(\d+)',obj)}
argc['wsprintfW']=0
names={}
for dll in p.DIRECTORY_ENTRY_IMPORT:
    for f in dll.imports:
        addr=0x1000000+16*len(names);names[addr]=f.name.decode()
        put(f.address,addr)
        u.mem_write(addr,b'\x90\xc2'+struct.pack('<H',4*argc[names[addr]]))
clock=1000
funcs={};ui={};windows={};rects={};texts=[];nextwindow=100;capture=0;dib=0x1300000
pin={'check':1,'style':8,'title':'','events':[],'clicks':0}
mini={'checked':0,'visible':{},'size':None}
def hook(u,addr,size,ctx):
    global nextwindow,clock,capture
    if addr%16: return
    if addr==0x100ff00: u.emu_stop();return
    f=names[addr];sp=u.reg_read(UC_X86_REG_ESP);a=[word(sp+4*i+4) for i in range(15)]
    out=1
    if f=='RegisterClassW':funcs[getstr(word(a[0]+36))]=word(a[0]+4)
    elif f=='GetDeviceCaps':out=96
    elif f=='GetSystemMetrics':out={0:1366,1:768,78:1366,79:768}.get(a[0],0)
    elif f=='CreateWindowExW':
        key=getstr(a[1]);out=nextwindow;nextwindow+=1
        windows[key]=out;ui[a[9]]=out;rects[out]=a[4:8]
    elif f=='PeekMessageW' and pin['events']:
        put(a[0],windows['ScreenMeter'],0x100,0x77,pin['events'].pop(0),0,0,0)
    elif f=='SendMessageW' and a[0]==ui.get(13):
        if a[1]==0xf0:out=pin['check']
        if a[1]==0xf1:pin['check']=a[2]
        if a[1]==0xf5:pin['clicks']+=1;pin['check']^=1
    elif f=='SendMessageW' and a[0]==ui.get(18) and a[1]==0xf0:out=mini['checked']
    elif f=='ShowWindow':mini['visible'][a[0]]=bool(a[1])
    elif f=='GetMonitorInfoW':put(a[1]+20,0,0,1366,768)
    elif f=='SetWindowPos':
        if not a[6]&4:pin['style']=8 if a[1]==0xffffffff else 0
        if a[0]==windows['ScreenMeter'] and not a[6]&1:mini['size']=a[4:6]
    elif f=='GetWindowLongW':out=pin['style']
    elif f=='SetWindowTextW' and a[0]==windows['ScreenMeter']:pin['title']=getstr(a[1])
    elif f=='GetTickCount64' :out=clock;u.reg_write(UC_X86_REG_EDX,0)
    elif f=='SetCapture':capture=a[0]
    elif f=='GetCapture':out=capture
    elif f=='ReleaseCapture':capture=0
    elif f=='MessageBoxW':raise RuntimeError(getstr(a[1]))
    elif f=='CreateDIBSection':put(a[3],dib)
    elif f=='MsgWaitForMultipleObjectsEx':u.emu_stop();return
    elif f in ('PeekMessageW','IsIconic','IntersectRect'):out=0
    elif f=='GetWindowRect':put(a[1],100,100,512,568)
    elif f=='GetTextExtentPoint32W':put(a[3],a[2]*9,15)
    elif f=='lstrlenW':out=len(getstr(a[0]))
    elif f=='lstrcpyW':setstr(a[0],getstr(a[1]));out=a[0]
    elif f=='wsprintfW':
        fmt=getstr(a[1]);s=fmt%tuple(a[2:2+fmt.count('%')]);setstr(a[0],s);out=len(s)
    elif f=='DrawTextW':texts.append(getstr(a[1]))
    elif f=='SendMessageW' and a[1]==0x147:out=4
    u.reg_write(UC_X86_REG_EAX,out)
u.hook_add(UC_HOOK_CODE,hook,begin=0x1000000,end=0x100ffff)
u.emu_start(base+p.OPTIONAL_HEADER.AddressOfEntryPoint,0,count=10000000)
print('Initialized',windows,rects)
assert len(rects)==10
save=u.context_save()
def msg(name,m,w=0,l=0):
    u.context_restore(save);u.reg_write(UC_X86_REG_ESP,st-0x5000)
    put(st-0x5000,0x100ff00,windows[name],m,w,l)
    u.emu_start(funcs[name],0,count=30000000)
    assert u.reg_read(UC_X86_REG_EIP)==0x100ff00
def main(m,w=0,l=0):msg('ScreenMeter',m,w,l)
for n in [1,2]:
    pin['events']=[0,1<<30]
    u.context_restore(save)
    u.emu_start(u.reg_read(UC_X86_REG_EIP)+1,0,count=1000000)
    assert pin['clicks']==n
    main(273,13)
    assert pin['style']==(0 if n==1 else 8)
    assert ('未置顶' if n==1 else '已置顶') in pin['title']
print('F8 toggle and key repeat OK')
main(15);print(texts);assert '请框选屏幕上的一个数字' in texts
main(273,10);msg('MeterPick',513,1,100|(100<<16));msg('MeterPick',512,1,250|(145<<16));msg('MeterPick',514,0,250|(145<<16));main(0x8001,1)
def sample(s):
    global clock
    a=Image.new('RGBA',(150,45),'black')
    ImageDraw.Draw(a).text((8,1),s,font=ImageFont.truetype('/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf',32),fill='lime')
    u.mem_write(dib,a.tobytes())
    clock+=210
    u.context_restore(save)
    u.emu_start(u.reg_read(UC_X86_REG_EIP)+1,0,count=40000000)
    assert names.get(u.reg_read(UC_X86_REG_EIP))=='MsgWaitForMultipleObjectsEx'
    texts.clear();main(15);print(texts)
for s in ['-1.500','2.000','1.000','0.500','']:sample(s)
assert all(s in texts for s in ['0.5000','2.000','-1.500','3.500','+1.5000','-2.0000','有效 4 / 5 次'])
def view(on):
    mini['checked']=on
    main(273,18);texts.clear();main(15)
    assert mini['size']==([196,106] if on else [412,468])
    assert all(mini['visible'][ui[i]]==bool(not on) for i in range(10,18))
    assert pin['style']==8
view(1)
assert texts==['平均值','最大值','最小值','0.5000','2.000','-1.500'],texts
sample('3.000')
assert texts==['平均值','最大值','最小值','1.0000','3.000','-1.500'],texts
view(0)
assert '有效 5 / 6 次' in texts and '1.0000' in texts and '当前读数' in texts
print('Compact mode, continued sampling, restore, topmost OK')
main(273,11);texts.clear();main(15);assert '已暂停  ·  统计已冻结' in texts
main(273,11);sample('0.1234');assert '0.12340' in texts
main(273,12);texts.clear();main(15);assert '有效 0 / 0 次' in texts
print('x86 smoke OK')
