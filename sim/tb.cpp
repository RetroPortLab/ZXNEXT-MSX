#include "Vtb_top.h"
#include "Vtb_top___024root.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <map>
// tb out frames every [key=value ...] [@frame:row.bit+hold ...]: rom files main= logo= sub= music= disk= c1= c2=, k1 m1 b1 k2 m2 speed on hz
static Vtb_top*t; static std::map<std::string,std::string> kv;
static long load(const char*k,uint32_t a){ if(!kv.count(k))return 0; FILE*f=fopen(kv[k].c_str(),"rb"); if(!f){printf("no %s\n",kv[k].c_str());exit(1);} long n=0;int c; while((c=fgetc(f))!=EOF)t->rootp->tb_top__DOT__sram[a+n++]=c; fclose(f); return n;}
int main(int c,char**v){ Verilated::commandArgs(c,v); t=new Vtb_top; const char*out=v[1]; int frames=atoi(v[2]),every=atoi(v[3]);
	struct K{int f,row,bit,h;}; std::vector<K> ks;
	for(int i=4;i<c;i++){ if(v[i][0]=='+')continue; if(v[i][0]=='@'){K k;sscanf(v[i]+1,"%d:%d.%d+%d",&k.f,&k.row,&k.bit,&k.h);ks.push_back(k);} else {char*e=strchr(v[i],'=');kv[std::string(v[i],e-v[i])]=e+1;} }
	t->clk=0;t->eval(); int on=0; load("main",0x20000); if(load("logo",0x28000))on|=1; if(load("sub",0x30000))on|=2; if(load("music",0x2C000))on|=4; if(load("disk",0x3C000))on|=8; if(load("kdrv",0x34000))on|=16; {auto*m=&t->rootp->tb_top__DOT__sram[0x20000]; for(int i=0;i<0x7FFD;i++) if(m[i]==0xDB&&m[i+1]==0xF4&&m[i+2]==0x2F) t->f4_inv=1;} long s1=load("c1",0x100000),s2=load("c2",0x300000);
	auto N=[&](const char*k,int d){return kv.count(k)?(int)strtol(kv[k].c_str(),0,0):d;};
	int b=0; auto mask=[](long s){int m=1;while(m*8192<s)m*=2;return m-1;};
	t->rom_on=on; t->k1=N("k1",s1?1:0); t->m1=N("m1",mask(s1)); t->bs1=N("b1",1); t->k2=N("k2",s2?1:0); t->m2=N("m2",mask(s2)); t->bs2=N("b2",1); t->speed=N("speed",0); t->force_hz=N("hz",0)!=0; t->hz50=N("hz",0)==50; t->joy1=0x3F;t->kb_col=0xFF;
	std::vector<uint8_t> dk[2]; for(int i=0;i<2;i++){const char*n=i?"d2":"d1"; if(kv.count(n)){FILE*f=fopen(kv[n].c_str(),"rb");int ch;while((ch=fgetc(f))!=EOF)dk[i].push_back(ch);fclose(f);t->disk_in|=1<<i;}} t->disk_style=N("dstyle",1);
	int ds=0,di=0,dw=0,nsec=0;long doff=0;int dd=0;
	t->reset=1;t->cold=1; std::vector<uint8_t> im(1368/2*330*3,0); int fr=0,x=0,y=0; bool pv=0,ph=0; long clk=0,last=0; FILE*wav=kv.count("snd")?fopen(kv["snd"].c_str(),"wb"):0;
	while(fr<frames){ t->clk=1;t->eval(); clk++; if(clk==200){t->reset=0;t->cold=0;}
		// the firmware's part: sectors of 720K (80 x 2 x 9) or 360K (80 x 1 x 9) images
		t->sbw=0; switch(ds){
			case 0: if(t->sd_rd||t->sd_wr){uint32_t L=t->sd_lba;dd=t->disk_drive;int tr=(L>>8)&255,sd=(L>>16)&1,sc=L&255,ra=(L>>18)&1;dw=t->sd_wr;int sides=dk[dd].size()>400000?2:1; if(ra)sc=sc%9+1;
				doff=((tr*sides+sd)*9L+sc-1)*512; bool ok=sc>=1&&sc<=9&&sd<sides&&doff+512<=(long)dk[dd].size(); t->sd_res=(ok?0x80000000u:0)|2u<<24|(ra?tr<<16|sd<<8|sc:0);
				if(kv.count("dlog"))printf("%s drive %d track %d side %d sector %d%s%s\n",dw?"WRITE":"read",dd,tr,sd,sc,ra?" id":"",ok?"":" MISSING"); nsec++; t->sd_ack=1; di=0; ds=(ok&&!ra)?1:3;} break;
			case 1: if(!dw){t->sba=di;t->sbd=dk[dd][doff+di];t->sbw=1;if(++di==512)ds=3;} else {t->sba=di;ds=2;} break;
			case 2: if(++dw>4){dw=1;dk[dd][doff+di]=t->sbq;ds=++di==512?3:1;} break;
			case 3: if(++di>560){t->sd_ack=0;ds=4;di=0;} break;
			case 4: if(!t->sd_rd&&!t->sd_wr&&++di>40)ds=0; break; }
		uint8_t q=0xFF; for(auto&k:ks) if(fr>=k.f&&fr<k.f+k.h&&k.row==t->kb_row) q&=~(1<<k.bit); t->kb_col=q;
		if(wav&&clk%487==0){int s=(int)t->audio*24-3000+(int16_t)t->opll+(int16_t)t->scc; if(s>32767)s=32767;if(s<-32768)s=-32768; int16_t w=s;fwrite(&w,2,1,wav);}
		if(clk&1){ if(t->hs&&!ph){y++;x=0;} ph=t->hs; if(t->vs&&!pv){ if(fr&&fr%every==0){char n[200];sprintf(n,"%s_%04d.ppm",out,fr);FILE*f=fopen(n,"wb");fprintf(f,"P6 684 %d 255\n",y);fwrite(im.data(),1,684L*y*3,f);fclose(f);printf("%s lines %d clk/frame %ld pc %04x\n",n,y,clk-last,t->dbg_a);} last=clk; fr++; y=0; std::fill(im.begin(),im.end(),0);} pv=t->vs;
			if(y<330&&x<684){uint8_t*p=&im[(y*684+x)*3]; p[0]=t->r<<2;p[1]=t->g<<2;p[2]=t->b<<2;} x++; }
		t->clk=0;t->eval(); }
	if(kv.count("dsave")){FILE*f=fopen(kv["dsave"].c_str(),"wb");fwrite(dk[0].data(),1,dk[0].size(),f);fclose(f);} if(nsec)printf("sectors %d\n",nsec);
	if(wav)fclose(wav); return 0; }
