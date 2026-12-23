#include "Vtb.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>
Vtb*t; long long sd[2],sa[2],so[2],n,tr[2][2];int last[2][2]; int rdbad=0;
void tick(){t->clk=0;t->eval();t->clk=1;t->eval();
 int o[2]={(int16_t)(t->o1<<1)>>1,(int16_t)(t->o2<<1)>>1},m[2]={(int16_t)(t->n1<<1)>>1,(int16_t)(t->n2<<1)>>1};
 for(int i=0;i<2;i++){sd[i]+=llabs(o[i]-m[i]);sa[i]+=llabs(o[i]);so[i]+=llabs(m[i]);if(o[i]!=last[0][i])tr[0][i]++;if(m[i]!=last[1][i])tr[1][i]++;last[0][i]=o[i];last[1][i]=m[i];} n++;}
void run(int k){while(k--)tick();}
void wrr(int c,int a,int d){t->req=1<<c;t->wr=1;t->adr=a;t->d=d;tick();t->wr=0;run(3);t->req=0;run(8);}
int rdd(int c,int a){t->req=1<<c;t->wr=0;t->adr=a;run(3);int o=c?t->qo2:t->qo1,nn=t->qn;if(o!=nn){rdbad++;if(rdbad<6)printf("read %d %02x old %02x new %02x\n",c,a,o,nn);}t->req=0;run(6);return nn;}
void rep(const char*s){printf("%-34s",s);for(int i=0;i<2;i++)printf(" | chip%d level %6.1f %6.1f steps %6lld %6lld",i+1,(double)sa[i]/n,(double)so[i]/n,tr[0][i],tr[1][i]);printf("\n");tr[0][0]=tr[0][1]=tr[1][0]=tr[1][1]=0;sd[0]=sd[1]=sa[0]=sa[1]=so[0]=so[1]=n=0;}
int main(){t=new Vtb;t->reset=1;t->pc=2;t->pm=0;run(2000);t->reset=0;run(100);
 srand(5);
 // chip 1 an SCC, chip 2 an SCC+ (first in its SCC mode)
 for(int c=0;c<2;c++){for(int w=0;w<4;w++)for(int i=0;i<32;i++)wrr(c,w*32+i,(w==0?i*8:w==1?(i<16?0x7f:0x80):w==2?(int)(100*sin(i*0.196)):rand())&255);
  int f[5]={0x1ac,0x0d6,0x11d,0x023,0x7ff};for(int k=0;k<5;k++){wrr(c,0x80+2*k,(f[k]+c*37)&255);wrr(c,0x81+2*k,(f[k]+c*37)>>8);wrr(c,0x8a+k,15-2*k-c);}
  wrr(c,0x8f,0x1f);}
 run(400000);rep("five channels each");
 for(int c=0;c<2;c++)for(int a=0;a<0xc0;a+=1)rdd(c,a);
 wrr(0,0x80,9);wrr(0,0x81,0);wrr(1,0x82,8);wrr(1,0x83,0);wrr(0,0x8f,1);wrr(1,0x8f,2);run(200000);rep("period 9, and 8 (stands still)");wrr(1,0x8f,1);
 wrr(0,0x8f,4);wrr(0,0xe0,0x20);for(int k=0;k<200;k++){wrr(0,0x84,9+rand()%240);run(rand()%3000);}run(100000);rep("frequency writes, wave restart");
 wrr(0,0xe0,0);wrr(0,0x8f,0x05);wrr(1,0x8f,0x12);for(int k=0;k<5;k++)wrr(1,0x8a+k,rand()&15);run(300000);rep("channels off, volumes");
 // the SCC+ in its own mode: registers at A0, five waves
 t->pm=2;for(int i=0;i<32;i++)wrr(1,0x80+i,(i*37)&255);for(int k=0;k<5;k++){wrr(1,0xa0+2*k,0x40+k*33);wrr(1,0xa1+2*k,k&1);wrr(1,0xaa+k,12);}wrr(1,0xaf,0x1f);
 wrr(0,0x8f,0x1f);for(int i=0;i<32;i++)wrr(0,0x60+i,i<8?0x70:0x90);run(400000);rep("SCC+ mode; SCC's wave 4 rewritten");
 for(int c=0;c<2;c++)for(int a=0;a<0xc0;a+=1)rdd(c,a);
 wrr(0,0xe0,0x40);for(int i=0;i<32;i++)wrr(0,i,0x55);wrr(0,0xe0,0x02);run(200000);rep("deform: write protect, 8-bit period");
 printf("reads that differ: %d\n",rdbad);return 0;}
