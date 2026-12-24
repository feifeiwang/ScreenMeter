#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include "meter.h"
/* No CRT, no external files. */
int _tls_index, _fltused=1;
void *memset(void *a,int c,size_t n){volatile unsigned char *p=a;while(n--)*p++=(unsigned char)c;return a;}
void *memcpy(void *a,const void *b,size_t n){volatile unsigned char *p=a;const unsigned char *q=b;while(n--)*p++=*q++;return a;}
#define INK RGB(20,43,64)
#define SOFT RGB(78,99,119)
#define MUTE RGB(109,130,148)
#define TEAL RGB(4,119,107)
#define WARN RGB(172,73,13)
#define PALE RGB(228,245,241)
#define LINE RGB(217,226,233)
#define PAGE RGB(242,246,249)
#define WHITE RGB(255,255,255)
#define W 412
#define H 468
enum { PICK=10, HOLD, CLEAR, PIN, HELP, WINDOW, SPEED, DECIMALS, COMPACT };
#define MINI_W 196
#define MINI_H 106
static int compact;
enum { SMALL, NORMAL, BOLD, NUMBER, LARGE, MID, TINY, N_FONTS };
static HINSTANCE instance;
static HWND mainWindow,overlay,ctrl[20];
static HFONT fonts[N_FONTS];
static HDC buffer,grab;
static HBITMAP frame,initial,back,oldBack;
static unsigned char *pixels;
static int dpi=96,gw,gh,drag,available,paused,pinned=1,state,preview;
static RECT region,selection;
static POINT origin;
static int periods[]={1,2,3,5,10,15,20,30,60,120,300,600};
static int speeds[]={50,100,200,500,1000};
static int duration=10000,interval=100,precision=-1;
static uint64_t due,now,started;
static Reading current;
/* Unchanged frames are counted again, but skip classification. */
static unsigned char previous[WIDTH*HEIGHT*4];
static int cached, lastOK;
static int recognize(void){
    int n=gw*gh*4;
    if(cached){
        int i=0;
        while(i<n && pixels[i]==previous[i])i++;
        if(i==n)return lastOK;
    }
    for(int i=0;i<n;i++)previous[i]=pixels[i];
    cached=1;lastOK=readScreen(pixels,gw,gh,precision,&current);
    return lastOK;
}
static Stats stats;
static History history;
static int px(int v){return (v*dpi+48)/96;}
static RECT rect(int x,int y,int w,int h){RECT r={px(x),px(y),px(x+w),px(y+h)};return r;}
static void paintRect(HDC dc,RECT r,COLORREF col){
    SetDCBrushColor(dc,col);FillRect(dc,&r,GetStockObject(DC_BRUSH));
}
static void fill(int x,int y,int w,int h,COLORREF col){paintRect(buffer,rect(x,y,w,h),col);}
static void label(HDC dc,RECT r,const WCHAR *text,int f,COLORREF c,UINT align){
    HFONT old=SelectObject(dc,fonts[f]);
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,c);
    DrawTextW(dc,text,-1,&r,align|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
    SelectObject(dc,old);
}
static void text(int x,int y,int w,int h,const WCHAR*str,int f,COLORREF c){
    label(buffer,rect(x,y,w,h),str,f,c,DT_LEFT);
}
static void number(int x,int y,int width,int height,const WCHAR *str,int font,COLORREF c){
    int seq[]={LARGE,MID,NUMBER,TINY,SMALL};
    for(int i=0;i<5;i++){
        if(font==seq[i]){
            SIZE sz;HFONT old=SelectObject(buffer,fonts[font]);
            GetTextExtentPoint32W(buffer,str,lstrlenW(str),&sz);SelectObject(buffer,old);
            if(sz.cx<=px(width)||i==4)break;
            font=seq[i+1];
        }
    }
    text(x,y,width,height,str,font,c);
}
/* Format fixed point with an extra digit on averages. Input is limited to 13 digits. */
static void format(WCHAR *dst,double v,int dp,int sign){
    int neg=v<0;if(neg)v=-v;
    double scale=1;for(int i=0;i<dp;i++)scale*=10;
    while(dp>0&&v*scale>8e15){dp--;scale*=0.1;}
    uint64_t n=(uint64_t)(v*scale+.5);
    if(neg&&n)*dst++=L'-';else if(sign)*dst++=(WCHAR)sign;
    WCHAR temp[40];int k=0;
    do{
        if(dp&&k==dp)temp[k++]=L'.';
        temp[k++]=(WCHAR)(L'0'+n%10);n/=10;
    }while(n||k<=dp||(dp&&k==dp+1));
    while(k)*dst++=temp[--k];
    *dst=0;
}
static void metric(int x,int y,int w,int h,double v,int dp,int sign,int font,COLORREF c){
    WCHAR b[48];if(stats.count)format(b,v,dp,sign);else lstrcpyW(b,L"—");
    number(x,y,w,h,b,font,c);
}
static void plot(void){
    int x=px(28),y=px(287),ww=px(356),hh=px(44);
    double span=stats.high-stats.low;
    int av=y+hh/2;
    if(span>0)av=y+(int)((stats.high-stats.mean)/span*hh+.5);
    paintRect(buffer,(RECT){x,av,x+ww,av+1},RGB(189,215,218));
    if(!stats.count){
        fill(105,296,202,26,WHITE);
        label(buffer,rect(108,296,196,26),available?L"等待读数":L"框选后显示变化趋势",SMALL,SOFT,DT_CENTER);return;
    }
    HPEN pen=CreatePen(PS_SOLID,px(2),TEAL);HPEN old=SelectObject(buffer,pen);
    int path=0,lastx=0,lasty=0;
    for(int i=0;i<history.len;i++){
        Sample s=history.data[(history.head+i)%CAP];
        if(!s.ok){path=0;continue;}
        int u=x+ww-(int)(((now-s.ms)*ww)/duration);
        int v=span>0?y+(int)((stats.high-s.value)*hh/span+.5):av;
        if(path&&lastx==u&&lasty==v)continue;
        if(path)LineTo(buffer,u,v);else MoveToEx(buffer,u,v,NULL);
        path=1;lastx=u;lasty=v;
    }
    if(path)paintRect(buffer,(RECT){lastx-2,lasty-2,lastx+3,lasty+3},TEAL);
    SelectObject(buffer,old);DeleteObject(pen);
}
static void render(void){
    WCHAR b[96];int dp=stats.dp,extra=lesser(dp+1,9);
    if(compact){
        fill(0,0,MINI_W,MINI_H,LINE);
        fill(1,1,MINI_W-2,MINI_H-2,WHITE);
        fill(8,26,MINI_W-16,1,LINE);
        text(10,28,50,25,L"平均值",SMALL,SOFT);
        text(10,53,50,25,L"最大值",SMALL,SOFT);
        text(10,78,50,25,L"最小值",SMALL,SOFT);
        metric(65,28,125,25,stats.mean,extra,0,NUMBER,TEAL);
        metric(65,53,125,25,stats.high,dp,0,NUMBER,INK);
        metric(65,78,125,25,stats.low,dp,0,NUMBER,INK);
        return;
    }
    fill(0,0,W,H,PAGE);
    fill(0,0,W,43,WHITE);
    fill(0,42,W,1,LINE);
    const WCHAR *status=L"请框选屏幕上的一个数字";
    COLORREF dot=SOFT;
    if(available){
        if(paused)status=L"已暂停  ·  统计已冻结";
        else if(state==1){status=L"正在采样";dot=TEAL;}
        else if(state==2){status=L"面板挡住了选区，请移开";dot=WARN;}
        else if(state==3){status=L"无法截取选区，请重新框选";dot=WARN;}
        else if(state==4){status=L"读数未通过校验，已跳过";dot=WARN;}
        else status=L"正在等待读数";
    }
    fill(17,17,8,8,dot);text(31,4,146,34,status,SMALL,dot);
    fill(12,54,388,286,WHITE);
    text(27,64,170,21,L"当前读数",SMALL,SOFT);
    text(244,64,136,21,L"选区原图",SMALL,SOFT);
    if(state==1){
        int k=0;while(current.raw[k]){b[k]=(WCHAR)current.raw[k];k++;}b[k]=0;
    }else lstrcpyW(b,L"—");
    number(25,84,207,48,b,LARGE,TEAL);
    fill(244,87,140,40,PAGE);
    if(preview&&frame){
        int ww=lesser(px(138),gw*3),hh=gh*ww/gw;
        if(hh>px(38)){hh=px(38);ww=gw*hh/gh;}
        StretchBlt(buffer,px(314)-ww/2,px(107)-hh/2,greater(ww,1),greater(hh,1),grab,0,0,gw,gh,SRCCOPY);
    }else label(buffer,rect(244,87,140,40),L"等待截图",SMALL,MUTE,DT_CENTER);
    fill(27,139,358,1,LINE);
    text(27,148,117,20,L"平均值",SMALL,SOFT);
    text(154,148,108,20,L"最大值",SMALL,SOFT);
    text(277,148,108,20,L"最小值",SMALL,SOFT);
    metric(26,168,121,30,stats.mean,extra,0,NUMBER,INK);
    metric(153,168,117,30,stats.high,dp,0,NUMBER,INK);
    metric(276,168,115,30,stats.low,dp,0,NUMBER,INK);
    text(27,202,119,20,L"峰峰值",SMALL,SOFT);
    text(154,202,112,20,L"高于均值",SMALL,SOFT);
    text(277,202,110,20,L"低于均值",SMALL,SOFT);
    metric(26,222,121,30,stats.high-stats.low,dp,0,NUMBER,INK);
    metric(153,222,117,30,stats.high-stats.mean,extra,'+',NUMBER,TEAL);
    metric(276,222,115,30,stats.mean-stats.low,extra,'-',NUMBER,SOFT);
    fill(27,258,358,1,LINE);
    int elapsed=available&&now>=started?lesser(duration,(int) ((now-started)>600000?600000:(now-started))):0;
    if(available&&elapsed<duration)wsprintfW(b,L"已采 %d.%d / %d 秒",elapsed/1000,elapsed%1000/100,duration/1000);
    else wsprintfW(b,L"最近 %d 秒",duration/1000);
    text(27,262,175,21,b,SMALL,SOFT);
    wsprintfW(b,L"有效 %d / %d 次",stats.count,stats.total);
    label(buffer,rect(194,262,190,21),b,SMALL,stats.count<stats.total?WARN:SOFT,DT_RIGHT);
    plot();
    text(16,348,110,21,L"统计时长（秒）",SMALL,SOFT);
    text(144,348,121,21,L"采样间隔（毫秒）",SMALL,SOFT);
    text(280,348,116,21,L"小数位校验",SMALL,SOFT);
}
static void clearHistory(void){
    history.head=history.len=0;stats=(Stats){0};state=preview=cached=0;
    now=started=GetTickCount64();due=now+70;
    InvalidateRect(mainWindow,NULL,FALSE);
}
static void releaseFrame(void){
    if(frame){SelectObject(grab,initial);DeleteObject(frame);frame=NULL;pixels=NULL;}
}
static int prepareFrame(RECT r){
    int w=r.right-r.left,h=r.bottom-r.top;
    BITMAPINFO bi={0};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth=w;bi.bmiHeader.biHeight=-h;bi.bmiHeader.biPlanes=1;
    bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
    void *ptr=NULL;
    HBITMAP bmp=CreateDIBSection(grab,&bi,DIB_RGB_COLORS,&ptr,NULL,0);
    if(!bmp)return 0;
    releaseFrame();frame=bmp;initial=SelectObject(grab,bmp);pixels=ptr;gw=w;gh=h;region=r;
    return 1;
}
static void tick(void){
    RECT r,intersection;int ok=0;preview=0;
    now=GetTickCount64();
    if(!IsIconic(mainWindow)&&IsWindowVisible(mainWindow)&&GetWindowRect(mainWindow,&r)&&IntersectRect(&intersection,&r,&region))state=2;
    else {
        HDC screen=GetDC(NULL);
        if(screen){
            preview=BitBlt(grab,0,0,gw,gh,screen,region.left,region.top,SRCCOPY|CAPTUREBLT);
            GdiFlush();ReleaseDC(NULL,screen);
        }
        if(preview){ok=recognize();state=ok?1:4;}else state=3;
    }
    appendSample(&history,(Sample){now,current.value,ok,current.dp});
    stats=summarize(&history,now,duration);
    if(!IsIconic(mainWindow))InvalidateRect(mainWindow,NULL,FALSE);
}
#define PICKED (WM_APP+1)
static void finishPick(HWND h,int success){
    drag=0;
    if(GetCapture()==h)ReleaseCapture();
    overlay=NULL;
    DestroyWindow(h);
    PostMessageW(mainWindow,PICKED,success,0);
}
static void adjustSelection(LPARAM lp){
    int x=GET_X_LPARAM(lp),y=GET_Y_LPARAM(lp);
    selection=(RECT){lesser(origin.x,x),lesser(origin.y,y),greater(origin.x,x),greater(origin.y,y)};
}
static LRESULT CALLBACK overlayProc(HWND h,UINT m,WPARAM wp,LPARAM lp){
    switch(m){
    case WM_LBUTTONDOWN:
        origin=(POINT){GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};drag=1;SetCapture(h);
        adjustSelection(lp);InvalidateRect(h,NULL,FALSE);return 0;
    case WM_MOUSEMOVE:
        if(drag){RECT old=selection;adjustSelection(lp);
            InflateRect(&old,4,4);InvalidateRect(h,&old,FALSE);InvalidateRect(h,&selection,FALSE);}
        return 0;
    case WM_LBUTTONUP:
        if(drag){
            adjustSelection(lp);
            MapWindowPoints(h,NULL,(POINT*)&selection,2);
            finishPick(h,1);
        }return 0;
    case WM_CAPTURECHANGED: if(drag)finishPick(h,0);return 0;
    case WM_KEYDOWN: if(wp==VK_ESCAPE)finishPick(h,0);return 0;
    case WM_CLOSE:case WM_RBUTTONDOWN:finishPick(h,0);return 0;
    case WM_KILLFOCUS:if(overlay==h)PostMessageW(h,WM_CLOSE,0,0);return 0;
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{
        PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);
        paintRect(dc,ps.rcPaint,RGB(2,18,31));
        if(drag){
            RECT a=selection;paintRect(dc,a,RGB(0,255,210));
            InflateRect(&a,-2,-2);paintRect(dc,a,RGB(1,2,3));
        }else{
            RECT tip=rect(0,0,514,42);
            OffsetRect(&tip,-GetSystemMetrics(SM_XVIRTUALSCREEN)+(GetSystemMetrics(SM_CXSCREEN)-tip.right)/2,
                -GetSystemMetrics(SM_YVIRTUALSCREEN)+px(18));
            paintRect(dc,tip,RGB(0,0,0));
            label(dc,tip,L"拖动框选一个完整数字，四周留白，不含单位    ·    Esc 取消",BOLD,WHITE,DT_CENTER);
        }
        EndPaint(h,&ps);return 0;
    }}
    return DefWindowProcW(h,m,wp,lp);
}
static void beginPick(void){
    if(overlay)return;
    ShowWindow(mainWindow,SW_HIDE);drag=0;
    overlay=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_LAYERED,L"MeterPick",L"",
        WS_POPUP,GetSystemMetrics(SM_XVIRTUALSCREEN),GetSystemMetrics(SM_YVIRTUALSCREEN),
        GetSystemMetrics(SM_CXVIRTUALSCREEN),GetSystemMetrics(SM_CYVIRTUALSCREEN),
        NULL,NULL,instance,NULL);
    if(!overlay||!SetLayeredWindowAttributes(overlay,RGB(1,2,3),96,LWA_COLORKEY|LWA_ALPHA)){
        if(overlay)DestroyWindow(overlay);
        overlay=NULL;ShowWindow(mainWindow,SW_SHOW);
        MessageBoxW(mainWindow,L"无法打开选区，请检查显示环境。",L"屏幕读数",MB_OK|MB_ICONWARNING);return;
    }
    ShowWindow(overlay,SW_SHOW);SetForegroundWindow(overlay);SetFocus(overlay);
}
static void avoidRegion(void){
    RECT panel,temp;GetWindowRect(mainWindow,&panel);
    if(!IntersectRect(&temp,&panel,&region))return;
    MONITORINFO mi={0};mi.cbSize=sizeof(mi);
    if(!GetMonitorInfoW(MonitorFromRect(&region,MONITOR_DEFAULTTONEAREST),&mi))return;
    RECT a=mi.rcWork;int w=panel.right-panel.left,h=panel.bottom-panel.top,gap=px(14);
    int x=greater(a.left,lesser(a.right-w,panel.left)),y=greater(a.top,lesser(a.bottom-h,panel.top));
    if(region.right+gap+w<=a.right)x=region.right+gap;
    else if(region.left-gap-w>=a.left)x=region.left-gap-w;
    else if(region.bottom+gap+h<=a.bottom)y=region.bottom+gap;
    else if(region.top-gap-h>=a.top)y=region.top-gap-h;
    SetWindowPos(mainWindow,NULL,x,y,0,0,SWP_NOZORDER|SWP_NOSIZE|SWP_NOACTIVATE);
}
static void afterPick(int success){
    const WCHAR* error=NULL;
    if(success){
        int w=selection.right-selection.left,h=selection.bottom-selection.top;
        if(w<4||h<9||w>WIDTH||h>HEIGHT)error=L"请只框一个数字，宽 4 至 1024 像素，高 9 至 256 像素。";
        else if(!prepareFrame(selection))error=L"无法创建截图缓冲区。";
        else{
            available=1;paused=0;clearHistory();avoidRegion();
            EnableWindow(ctrl[HOLD],TRUE);EnableWindow(ctrl[CLEAR],TRUE);
            SetWindowTextW(ctrl[PICK],L"重新框选");
            SetWindowTextW(ctrl[HOLD],L"暂停");
        }
    }
    ShowWindow(mainWindow,SW_SHOW);SetForegroundWindow(mainWindow);
    if(error)MessageBoxW(mainWindow,error,L"屏幕读数",MB_ICONINFORMATION);
    due=GetTickCount64()+150;
}
static HWND child(int id,LPCWSTR cls,LPCWSTR title,DWORD style,int x,int y,int width,int height){
    HWND h=CreateWindowExW(0,cls,title,WS_CHILD|WS_VISIBLE|WS_TABSTOP|style,px(x),px(y),px(width),px(height),
          mainWindow,(HMENU)(UINT_PTR)id,instance,NULL);
    SendMessageW(h,WM_SETFONT,(WPARAM)fonts[NORMAL],TRUE);
    return ctrl[id]=h;
}
static void combo(int id,int x,int width,int *values,int count,int selected){
    HWND h=child(id,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL,x,373,width,270);
    for(int i=0;i<count;i++){
        WCHAR b[40];
        if(values)wsprintfW(b,L"%d",values[i]);
        else if(!i)lstrcpyW(b,L"自动");else wsprintfW(b,L"%d 位",i-1);
        SendMessageW(h,CB_ADDSTRING,0,(LPARAM)b);
    }
    SendMessageW(h,CB_SETCURSEL,selected,0);
    SendMessageW(h,CB_SETITEMHEIGHT,(WPARAM)-1,px(21));
}
static void controls(void){
    child(COMPACT,L"BUTTON",L"精简模式",BS_AUTOCHECKBOX,181,8,92,26);
    child(PIN,L"BUTTON",L"置顶",BS_AUTOCHECKBOX,276,8,62,26);
    SendMessageW(ctrl[PIN],BM_SETCHECK,BST_CHECKED,0);
    child(HELP,L"BUTTON",L"帮助",BS_OWNERDRAW,342,7,56,28);
    combo(WINDOW,16,112,periods,12,4);combo(SPEED,144,120,speeds,5,1);
    combo(DECIMALS,280,116,NULL,11,0);
    child(PICK,L"BUTTON",L"框选数字",BS_OWNERDRAW,16,413,162,40);
    child(HOLD,L"BUTTON",L"暂停",BS_OWNERDRAW,188,413,100,40);
    child(CLEAR,L"BUTTON",L"清空",BS_OWNERDRAW,298,413,98,40);
    EnableWindow(ctrl[HOLD],FALSE);EnableWindow(ctrl[CLEAR],FALSE);
}
static void drawButton(DRAWITEMSTRUCT *d){
    int off=(d->itemState&ODS_DISABLED),down=(d->itemState&ODS_SELECTED),primary=d->CtlID==PICK;
    RECT r=d->rcItem;
    WCHAR b[32];GetWindowTextW(d->hwndItem,b,32);
    paintRect(d->hDC,r,primary?TEAL:LINE);InflateRect(&r,-1,-1);
    paintRect(d->hDC,r,primary?(down?INK:TEAL):(down?PALE:WHITE));
    label(d->hDC,r,b,d->CtlID==HELP?NORMAL:BOLD,off?MUTE:primary?WHITE:INK,DT_CENTER);
    if(d->itemState&ODS_FOCUS){InflateRect(&r,-3,-3);DrawFocusRect(d->hDC,&r);}
}
static void help(void){
    MessageBoxW(mainWindow,
    L"精简模式只显示均值和极值。拖动数字移动面板，取消勾选恢复完整窗口。\n\n"
    L"本窗口激活时按 F8 或勾选右上角的置顶框，可切换置顶状态。\n\n"
    L"1. 拖框只包含一个完整数字，含正负号和小数点。四周留 2 至 5 像素空白，避开边线、单位和相邻数字。\n\n"
    L"2. 建议数字本身高 16 像素以上，背景纯色。固定小数位时请设置校验。核对几组原图和读数，再点清空开始。\n\n"
    L"3. 均值按窗口内成功采样的次数计算。相同读数重复计入。高于均值 = 最大值减均值，低于均值 = 最小值减均值，峰峰值 = 最大值减最小值。\n\n"
    L"4. 暂停会冻结结果。继续、重选或修改选项会重新统计。可最小化本面板，原数字仍需保持可见，移动后请重选。\n\n"
    L"只读屏幕显示值。遮挡、字体或刷新不同步都可能导致漏读或误判。不可替代原始采集数据。",
    L"屏幕读数  ·  使用说明",MB_OK|MB_ICONINFORMATION);
}
/* Change only the view. Keep the existing controls and sampling clock alive. */
static void switchView(void){
    int next=SendMessageW(ctrl[COMPACT],BM_GETCHECK,0,0)==BST_CHECKED;
    if(next==compact)return;
    RECT pos;
    GetWindowRect(mainWindow,&pos);
    compact=next;
    if(compact)for(int i=PICK;i<=DECIMALS;i++)ShowWindow(ctrl[i],SW_HIDE);
    DWORD style=WS_VISIBLE|WS_CLIPCHILDREN|
        (compact?WS_POPUP:(WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX));
    RECT r=rect(0,0,compact?MINI_W:W,compact?MINI_H:H);
    if(!compact)AdjustWindowRectEx(&r,style,FALSE,pinned?WS_EX_TOPMOST:0);
    int w=r.right-r.left,h=r.bottom-r.top,x=pos.left,y=pos.top;
    MONITORINFO mi={0};mi.cbSize=sizeof(mi);
    if(GetMonitorInfoW(MonitorFromRect(&pos,MONITOR_DEFAULTTONEAREST),&mi)){
        RECT a=mi.rcWork;
        x=greater(a.left,lesser(x,a.right-w));
        y=greater(a.top,lesser(y,a.bottom-h));
    }
    SetWindowLongW(mainWindow,GWL_STYLE,(LONG)style);
    SetWindowPos(mainWindow,NULL,x,y,w,h,SWP_FRAMECHANGED|SWP_NOZORDER|SWP_NOACTIVATE);
    SetWindowPos(ctrl[COMPACT],NULL,px(compact?9:181),px(compact?2:8),px(92),px(compact?23:26),
        SWP_NOZORDER|SWP_NOACTIVATE);
    if(!compact)for(int i=PICK;i<=DECIMALS;i++)ShowWindow(ctrl[i],SW_SHOWNA);
    if(available)avoidRegion();
    InvalidateRect(mainWindow,NULL,FALSE);
}
static void action(int id,int op){
    if(op==CBN_SELCHANGE&&id>=WINDOW&&id<=DECIMALS){
        int v=(int)SendMessageW(ctrl[id],CB_GETCURSEL,0,0);
        if(v<0)return;
        if(id==WINDOW)duration=periods[v]*1000;
        if(id==SPEED)interval=speeds[v];
        if(id==DECIMALS)precision=v-1;
        clearHistory();return;
    }
    if(op!=BN_CLICKED)return;
    switch(id){
    case COMPACT:switchView();break;
    case PICK:beginPick();break;
    case CLEAR:clearHistory();break;
    case HOLD:
        paused=!paused;
        SetWindowTextW(ctrl[HOLD],paused?L"继续":L"暂停");
        if(!paused)clearHistory();
        InvalidateRect(mainWindow,NULL,FALSE);break;
    case PIN:
        pinned=SendMessageW(ctrl[PIN],BM_GETCHECK,0,0)==BST_CHECKED;
        SetWindowPos(mainWindow,pinned?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
        pinned=(GetWindowLongW(mainWindow,GWL_EXSTYLE)&WS_EX_TOPMOST)!=0;
        SendMessageW(ctrl[PIN],BM_SETCHECK,pinned?BST_CHECKED:BST_UNCHECKED,0);
        SetWindowTextW(mainWindow,pinned?L"屏幕读数   ·   已置顶   [F8]":L"屏幕读数   ·   未置顶   [F8]");
        break;
    case HELP:help();break;
    }
}
static LRESULT CALLBACK mainProc(HWND h,UINT m,WPARAM wp,LPARAM lp){
    switch(m){
    case WM_LBUTTONDOWN:
        if(compact){
            POINT p;GetCursorPos(&p);
            SendMessageW(h,WM_NCLBUTTONDOWN,HTCAPTION,MAKELPARAM(p.x,p.y));
            return 0;
        }
        break;
    case WM_COMMAND:action(LOWORD(wp),HIWORD(wp));return 0;
    case WM_DRAWITEM:drawButton((DRAWITEMSTRUCT*)lp);return TRUE;
    case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN:
        SetBkColor((HDC)wp,WHITE);SetTextColor((HDC)wp,INK);return (LRESULT)GetStockObject(WHITE_BRUSH);
    case PICKED:afterPick((int)wp);return 0;
    case WM_ERASEBKGND:return 1;
    case WM_DISPLAYCHANGE:
        if(available){paused=1;SetWindowTextW(ctrl[HOLD],L"继续");InvalidateRect(h,NULL,FALSE);}return 0;
    case WM_PAINT:{
        PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);
        if(buffer){render();BitBlt(dc,0,0,px(compact?MINI_W:W),px(compact?MINI_H:H),buffer,0,0,SRCCOPY);}
        EndPaint(h,&ps);return 0;
    }
    case WM_DESTROY:PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(h,m,wp,lp);
}
static void init(void){
    instance=GetModuleHandleW(NULL);
    HDC dc=GetDC(NULL);
    int screenHeight=GetSystemMetrics(SM_CYSCREEN);
    dpi=greater(80,lesser(GetDeviceCaps(dc,LOGPIXELSY),(screenHeight-92)*96/H));
    buffer=CreateCompatibleDC(dc);grab=CreateCompatibleDC(dc);
    back=CreateCompatibleBitmap(dc,px(W),px(H));oldBack=SelectObject(buffer,back);ReleaseDC(NULL,dc);
    int sizes[N_FONTS]={13,14,14,21,35,27,16};
    for(int i=0;i<N_FONTS;i++){
        fonts[i]=CreateFontW(-px(sizes[i]),0,0,0,i>=BOLD?FW_BOLD:FW_NORMAL,FALSE,FALSE,FALSE,
        DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,
        i>=NUMBER?L"Segoe UI":L"Microsoft YaHei");
    }
    WNDCLASSW c={0};c.lpfnWndProc=mainProc;c.hInstance=instance;
    c.hCursor=LoadCursorW(NULL,IDC_ARROW);c.hIcon=LoadIconW(NULL,IDI_APPLICATION);c.lpszClassName=L"ScreenMeter";
    RegisterClassW(&c);
    c.lpfnWndProc=overlayProc;c.hCursor=LoadCursorW(NULL,IDC_CROSS);c.lpszClassName=L"MeterPick";RegisterClassW(&c);
    DWORD style=WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN;
    RECT r=rect(0,0,W,H);AdjustWindowRectEx(&r,style,FALSE,WS_EX_TOPMOST);
    mainWindow=CreateWindowExW(WS_EX_TOPMOST,L"ScreenMeter",L"屏幕读数   ·   已置顶   [F8]",style,
        CW_USEDEFAULT,CW_USEDEFAULT,r.right-r.left,r.bottom-r.top,NULL,NULL,instance,NULL);
    if(!mainWindow||!buffer||!back||!grab){MessageBoxW(NULL,L"窗口初始化失败。",L"屏幕读数",MB_ICONERROR);ExitProcess(1);}
    controls();ShowWindow(mainWindow,SW_SHOWNORMAL);UpdateWindow(mainWindow);
}
void start(void){
    init();MSG msg;
    for(;;){
        while(PeekMessageW(&msg,NULL,0,0,PM_REMOVE)){
            if(msg.message==WM_QUIT)goto done;
            if(!overlay && msg.message==WM_KEYDOWN && msg.wParam==VK_F8){
                if(!(msg.lParam & (1L<<30)))SendMessageW(ctrl[PIN],BM_CLICK,0,0);
                continue;
            }
            if(!overlay && msg.message==WM_KEYDOWN && msg.wParam==VK_TAB && IsDialogMessageW(mainWindow,&msg))continue;
            TranslateMessage(&msg);DispatchMessageW(&msg);
        }
        DWORD delay=INFINITE;
        if(available&&!paused&&!overlay){
            uint64_t t=GetTickCount64();
            if(t>=due){
                tick();due+=interval;
                t=GetTickCount64();if(due<=t)due=t+interval;
            }
            delay=(DWORD)(due-t);
        }
        MsgWaitForMultipleObjectsEx(0,NULL,delay,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
    }
done:
    releaseFrame();SelectObject(buffer,oldBack);DeleteObject(back);
    DeleteDC(buffer);DeleteDC(grab);for(int i=0;i<N_FONTS;i++)DeleteObject(fonts[i]);
    ExitProcess(0);
}
