/* Read one signed decimal from a tightly cropped BGRA display. All state is local to this process. */
#include <stdint.h>
#include "weights.h"
#define WIDTH 1024
#define HEIGHT 256
#define CAP 12200
static int lesser(int a,int b){return a<b?a:b;}
static int greater(int a,int b){return a>b?a:b;}
static int distance1(int a,int b){return a>=b?a-b:b-a;}
typedef struct {int l,t,r,b;} Box;
typedef struct {double value; int dp, digits; float score; char raw[24];} Reading;
static unsigned char level[WIDTH*HEIGHT];
static int digit(Box b,int stride,int threshold,float *certainty){
    int w=b.r-b.l,h=b.b-b.t;
    float feat[145]={0},hidden[65];
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        if(level[(b.t+y)*stride+b.l+x]<threshold) continue;
        int x0=x*10,x1=x0+10,y0=y*14,y1=y0+14;
        for(int j=y0/h;j*h<y1;j++){
            int dy=lesser(y1,(j+1)*h)-greater(y0,j*h);
            for(int i=x0/w;i*w<x1;i++)
                feat[j*10+i]+=dy*(lesser(x1,(i+1)*w)-greater(x0,i*w));
        }
    }
    for(int i=0;i<140;i++)feat[i]/=w*h;
    for(int i=140;i<144;i++)feat[i]=(float)w/h;
    feat[144]=1;
    for(int i=0;i<64;i++){
        float s=0;for(int j=0;j<145;j++)s+=W0[i][j]*feat[j];
        hidden[i]=(s>0?s/SCALE0:0);
    }
    hidden[64]=1;
    float best=-1e8f,second=best;int out=-1;
    for(int i=0;i<10;i++){
        float s=0;for(int j=0;j<65;j++)s+=W1[i][j]*hidden[j];
        if(s>best){second=best;best=s;out=i;}else if(s>second)second=s;
    }
    *certainty=(best-second)/SCALE1;
    return out;
}
static int plusShape(Box b,int w,int thr){
    int row=0,col=0,wh=b.r-b.l,ht=b.b-b.t;
    for(int y=b.t;y<b.b;y++){
        int n=0;for(int x=b.l;x<b.r;x++) n+=level[y*w+x]>=thr;
        if(n*5>=wh*4 && (y-b.t)*4>=ht-2 && (y-b.t)*4<=ht*3)row++;
    }
    for(int x=b.l;x<b.r;x++){
        int n=0;for(int y=b.t;y<b.b;y++)n+=level[y*w+x]>=thr;
        if(n*5>=ht*4 && (x-b.l)*4>=wh-2 && (x-b.l)*4<=wh*3)col++;
    }
    return row&&col;
}
static int parseLine(int w,int h,int thr,Reading* res){
    Box boxes[20]; int count=0,top=h,bot=0,active=0;
    for(int x=0;x<w;x++){
        int t=h,b=0;
        for(int y=0;y<h;y++)if(level[y*w+x]>=thr){if(y<t)t=y;b=y+1;}
        if(!b){active=0;continue;}
        if(t==0||b==h||!x||x==w-1)return 0;
        if(active){
            /* Separate the decimal point under the overhang of e.g. 7. */
            int connected=0;
            for(int y=t;y<b;y++)if(level[y*w+x]>=thr &&
                 (level[y*w+x-1]>=thr||level[(y-1)*w+x-1]>=thr||level[(y+1)*w+x-1]>=thr)){connected=1;break;}
            if(!connected)active=0;
        }
        if(!active){if(count>=20)return 0;boxes[count++]=(Box){x,t,x+1,b};active=1;}
        Box *a=&boxes[count-1]; a->r=x+1;a->t=lesser(a->t,t);a->b=greater(a->b,b);
        top=lesser(top,t);bot=greater(bot,b);
    }
    int H=bot-top,negative=0,dp=-1,n=0,p=0;
    if(H<7||!count)return 0;
    /* A hyphen can touch the lower left of a 4 or 0, particularly at 96 dpi.
       Split a narrow leading horizontal stroke if it precedes a full digit. */
    Box first=boxes[0];
    if((first.r-first.l)*100>=H*86 && count<20 &&
        !((first.b-first.t)*10<=H*9 && plusShape(first,w,thr))){
        int t=h,b=0,x=first.l;
        for(;x<first.r;x++){
            int nt=t,nb=b;
            for(int y=first.t;y<first.b;y++)if(level[y*w+x]>=thr){nt=lesser(nt,y);nb=greater(nb,y+1);}
            if((nb-nt)*5>H || (nt-top)*10<3*H || (nb-top)*10>9*H)break;

            t=nt;b=nb;
        }
        int length=x-first.l;
        if(length>=2 && length*10>=H*2 && length*10<=H*7 && (first.r-x)*10>=H*3 &&
           (first.r-x)*10<=H*9 && (t+b-2*top)*10<=H*16 && length>=2*(b-t)){
            for(int j=count;j>0;j--)boxes[j]=boxes[j-1];
            boxes[0]=(Box){first.l,t,x,b};boxes[1].l=x;count++;
        }
    }
    double v=0,divisor=1;
    float conf=100;
    for(int i=0;i<count;i++){
        Box b=boxes[i]; int bw=b.r-b.l,bh=b.b-b.t;
        if(i&&b.l-boxes[i-1].r>H*2+2)return 0;
        if(!i&&count>1&&(b.t+b.b-2*top)*10>=H*5&&(b.t+b.b-2*top)*10<=H*16){
            if(bw>=2*bh&&bh*3<=H&&bw>=2){
                int stem=0;
                for(int x=b.l;x<b.r;x++){
                    int cnt=0;for(int y=top;y<bot;y++)cnt+=level[y*w+x]>=thr/2;
                    stem=greater(stem,cnt);
                }
                if(stem>bh*2 && stem*2>H){res->raw[p++]='+';continue;}
                negative=1;res->raw[p++]='-';continue;}
            if(bw*4>=bh*3&&bw*3<=bh*4 && bh*10<=H*9 && plusShape(b,w,thr)){res->raw[p++]='+';continue;}
        }
        if(bh*10<=H*4&&bw*10<=H*5&&(bot-b.b)*4<=H){
            if(dp>=0||i==count-1)return 0;
            dp=0;res->raw[p++]='.';continue;
        }
        if(bh*10<6*H||bw*10>bh*12||bh<6||n>=13)return 0;
        float c; int d=digit(b,w,thr,&c);
        if(c<conf)conf=c;
        res->raw[p++]=(char)('0'+d);v=v*10+d;n++;
        if(dp>=0){dp++;divisor*=10;}
    }
    if(!n||dp>9)return 0;
    res->raw[p]=0;res->value=(negative?-v:v)/divisor;res->dp=greater(0,dp);res->digits=n;res->score=conf;
    return 1;
}
int readScreen(const unsigned char *bgra,int w,int h,int fixed,Reading *result){
    if(w<3||w>WIDTH||h<8||h>HEIGHT)return 0;
    int bg[3]={0};
    for(int c=0;c<3;c++){
        int hist[256]={0};
        for(int i=0;i<w;i++){hist[bgra[4*i+c]]++;hist[bgra[4*(w*(h-1)+i)+c]]++;}
        for(int i=0;i<h;i++){hist[bgra[4*i*w+c]]++;hist[bgra[4*(i*w+w-1)+c]]++;}
        int sum=0;
        for(int i=0;i<256;i++){sum+=hist[i];if(sum>=w+h){bg[c]=i;break;}}
    }
    int peak=0;
    for(int i=0;i<w*h;i++){
        int a=0,b=0;
        for(int c=0;c<3;c++){int z=distance1(bgra[4*i+c],bg[c]);a+=z;b=greater(b,z);}
        int y=(a+2*b)/5; level[i]=(unsigned char)y;peak=greater(peak,y);
    }
    if(peak<22)return 0;
    const int pct[]={47,36,57,66,28};
    Reading candidates[5]={0}; int n=0;
    for(int k=0;k<5;k++){
        Reading r={0};
        if(!parseLine(w,h,(pct[k]*peak+50)/100,&r))continue;
        if(fixed>=0 && r.dp!=fixed)continue;
        if(r.score<0.65f)continue;
        candidates[n++]=r;
    }
    float top=0,second=0;int win=-1;
    for(int i=0;i<n;i++){
        float s=0;int votes=0,prev=0;
        for(int j=0;j<n;j++)if(candidates[i].value==candidates[j].value&&candidates[i].dp==candidates[j].dp){
            if(j<i)prev=1;
            float sc=candidates[j].score;
            s+=1+(sc>6?6:sc)*.22f;
            votes++;
        }
        if(prev)continue;
        if(votes==1&&candidates[i].score<3.0f)continue;
        if(s>top){second=top;top=s;win=i;}else if(s>second)second=s;
    }
    if(win<0||top<1.35f*second)return 0;
    *result=candidates[win];return 1;
}
typedef struct {uint64_t ms;double value;int ok,dp;} Sample;
typedef struct {Sample data[CAP]; int head,len;} History;
typedef struct {double mean,low,high;int count,total,dp;} Stats;
static void appendSample(History *q,Sample x){
    if(q->len==CAP){q->head=(q->head+1)%CAP;q->len--;}
    q->data[(q->head+q->len++)%CAP]=x;
}
static Stats summarize(History *q,uint64_t now,int duration){
    Stats s={0};
    while(q->len&&now-q->data[q->head].ms>=(uint64_t)duration){
        q->head=(q->head+1)%CAP;q->len--;
    }
    s.total=q->len;
    for(int i=0;i<q->len;i++){
        Sample x=q->data[(q->head+i)%CAP];if(!x.ok)continue;
        if(!s.count||x.value<s.low)s.low=x.value;
        if(!s.count||x.value>s.high)s.high=x.value;
        s.mean+=(x.value-s.mean)/++s.count;s.dp=greater(s.dp,x.dp);
    }
    return s;
}
