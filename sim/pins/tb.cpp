// NEXTMSX at its pins: ROMs go in through the host port, then the MSX runs
#include <vector>
#include <cstdint>
#include "Vtb_shell.h"
#include "Vtb_shell___024root.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <map>
#include <vector>
#include <algorithm>
Vtb_shell*t; long hs8=0; std::vector<uint8_t> im(700*330*3,0); int px=0,py=0; bool pph=0;
#define H(x) t->rootp->tb_shell__DOT__core__DOT__soc__DOT__##x
void half(){ t->clk_mem=!t->clk_mem; if(t->clk_mem){ if((hs8&3)==0) t->clk_sys=1; else if((hs8&3)==2) t->clk_sys=0; hs8++; } t->eval(); }
void sysclk(){ for(int i=0;i<8;i++) half();
	if(t->ce){ if(!t->hbl&&!t->vbl&&px<700&&py<330){uint8_t*p=&im[(py*700+px)*3];p[0]=t->r<<2;p[1]=t->g<<2;p[2]=t->b<<2;} if(!t->hbl) px++; }
	if(t->hbl&&!pph){ if(px>0) py++; px=0; } pph=t->hbl; }
void hostw(uint32_t wa,uint16_t d){ H(dl_addr)=wa; H(dl_data)=d; H(dl_rd)=0; H(dl_req_t)=!H(dl_req_t); int n=0; while(H(dl_req_t)!=H(dl_ack_t)&&n++<100) sysclk(); if(n>=100){printf("host write: no ack\n");exit(1);} }
uint16_t hostr(uint32_t wa){ H(dl_addr)=wa; H(dl_rd)=1; H(dl_req_t)=!H(dl_req_t); int n=0; while(H(dl_req_t)!=H(dl_ack_t)&&n++<100) sysclk(); if(n>=100){printf("host read: no ack\n");exit(1);} return H(dl_q); }
int main(int argc,char**argv){
	std::map<std::string,std::string> kv; for(int i=4;i<argc;i++){std::string s=argv[i];auto p=s.find('=');if(p!=std::string::npos)kv[s.substr(0,p)]=s.substr(p+1);}
	auto N=[&](const char*k,int d){return kv.count(k)?atoi(kv[k].c_str()):d;};
	const char*out=argv[1]; int frames=atoi(argv[2]), every=atoi(argv[3]);
	t=new Vtb_shell; t->reset=1; for(int i=0;i<40;i++)sysclk(); t->reset=0; for(int i=0;i<20;i++)sysclk();
	// load through the host port, as the firmware will; check by reading back
	struct{const char*k;uint32_t at;int bit;}rm[]={{"main",0x020000,-1},{"logo",0x028000,0},{"sub",0x030000,1},{"music",0x02C000,2},{"disk",0x03C000,3},{"kdrv",0x034000,4},{"c1",0x100000,-1},{"c2",0x300000,-1}};
	int rom_on=0, f4inv=0, c1len=0; long nw=0, mism=0;
	for(auto&e:rm) if(kv.count(e.k)){ FILE*f=fopen(kv[e.k].c_str(),"rb"); if(!f){printf("no %s\n",kv[e.k].c_str());return 1;} std::vector<uint8_t> d; int c; while((c=fgetc(f))!=EOF)d.push_back(c); fclose(f); if(d.size()&1)d.push_back(0xff);
		if(!strcmp(e.k,"main")) for(size_t i=0;i+2<d.size();i++) if(d[i]==0xDB&&d[i+1]==0xF4&&d[i+2]==0x2F) f4inv=1;
		if(!strcmp(e.k,"c1")) c1len=d.size();
		for(size_t i=0;i<d.size();i+=2){ hostw((e.at+i)>>1, d[i]|d[i+1]<<8); nw++; }
		for(size_t i=0;i<d.size();i+=2*97){ if(hostr((e.at+i)>>1)!=(d[i]|d[i+1]<<8)) mism++; }
		if(e.bit>=0) rom_on|=1<<e.bit; }
	printf("loaded %ld words through the host port, read-back mismatches %ld\n",nw,mism);
	int k1=N("k1",c1len?1:0); H(dl_last)=k1|rom_on<<12; H(core_cfg8)=(uint32_t)(c1len?((c1len+8191)/8192-1):0)<<24;
	uint32_t cfg=N("speed",0)<<1|(kv.count("music")?1<<6:0)|f4inv<<8|1<<17|N("dstyle",1)<<18;
	H(core_cfg)=cfg|1<<19; for(int i=0;i<10;i++)sysclk(); H(core_cfg)=cfg|1; 
	int fr=0; bool pv=0; long hostrw=0,hostbad=0; uint32_t seed=1; FILE*wav=kv.count("snd")?fopen(kv["snd"].c_str(),"wb"):0; long clk=0;
	struct K{int f,row,bit,hold;}; std::vector<K> keys; for(int i=4;i<argc;i++) if(argv[i][0]=='@'){K k; sscanf(argv[i],"@%d:%d.%d+%d",&k.f,&k.row,&k.bit,&k.hold); keys.push_back(k);}
	while(fr<frames){
		sysclk(); clk++;
		if(wav&&clk%448==0){int16_t w=t->pcm;fwrite(&w,2,1,wav);}
		// the host port while the MSX runs: words in the top of cartridge 2's space (nothing there), written and read back
		if(N("hosttest",1)&&clk%61==0){ seed=seed*1103515245+12345; uint32_t wa=(0x3F0000>>1)+((seed>>8)&0xFFF); uint16_t d=seed>>16;
			H(dl_addr)=wa;H(dl_data)=d;H(dl_rd)=0;H(dl_req_t)=!H(dl_req_t); int n=0; while(H(dl_req_t)!=H(dl_ack_t)&&n++<4000){sysclk();clk++;}
			H(dl_addr)=wa;H(dl_rd)=1;H(dl_req_t)=!H(dl_req_t); while(H(dl_req_t)!=H(dl_ack_t)&&n++<4000){sysclk();clk++;}
			hostrw++; if(n>=4000||H(dl_q)!=d) hostbad++; }
		if(t->vs&&!pv){ uint32_t m[3]={0,0,0}; for(auto&k:keys) if(fr>=k.f&&fr<k.f+k.hold) m[k.row/4]|=1u<<((k.row%4)*8+k.bit); H(core_cfg3)=m[0];H(core_cfg4)=m[1];H(core_cfg5)=m[2];
			if(fr%every==0||fr==frames-1){char n[200];sprintf(n,"%s_%04d.ppm",out,fr);FILE*f=fopen(n,"wb");fprintf(f,"P6\n700 330\n255\n");fwrite(im.data(),1,im.size(),f);fclose(f);}
			fr++; py=0; std::fill(im.begin(),im.end(),0); }
		pv=t->vs; }
	printf("frames %d, SRAM rule breaks %u (and %u half-steps of both driving), host port while running: %ld tries, %ld bad\n",fr,t->bad,t->bad2,hostrw,hostbad);
	if(wav)fclose(wav); return 0; }
