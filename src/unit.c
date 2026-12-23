#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "meter.h"
static History q;
int main(void){
    appendSample(&q,(Sample){0,-2.5,1,1});
    appendSample(&q,(Sample){100,7,0,0});
    appendSample(&q,(Sample){200,-2.5,1,1});
    appendSample(&q,(Sample){300,1,1,0});
    Stats a=summarize(&q,999,1000);
    assert(a.count==3 && a.total==4 && a.dp==1 && a.high==1 && a.low==-2.5 && fabs(a.mean+4./3)<1e-10);
    a=summarize(&q,1000,1000);assert(a.count==2&&a.total==3&&a.mean==-.75);
    a=summarize(&q,1300,1000);assert(!a.count&&!a.total);
    q.len=q.head=0;
    for(int i=0;i<50000;i++){
        appendSample(&q,(Sample){(uint64_t)i*50,i,1,0});
        if(i%79==0){
            a=summarize(&q,i*50,600000);assert(a.count==lesser(i+1,12000)&&fabs(a.mean-(i-(a.count-1)*0.5))<1e-7);
        }
    }
    unsigned char buf[300*130*4]={0};
    uint32_t x=9;
    for(int i=0;i<10000;i++){
        int w=i%300,h=i%130;
        for(int j=0;j<w*h*4;j++){x=x*1664525u+1013904223u;buf[j]=(x>>20)&255;}
        Reading out;readScreen(buf,w,h,-1,&out);
    }
    puts("OK: rolling means, repeated samples, blanks, expiry, 10 min ring and noisy frames");
}
