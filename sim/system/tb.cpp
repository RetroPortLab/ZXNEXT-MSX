// NEXTMSX whole: the control CPU runs the real firmware from an SD card image
#include <vector>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <map>
#include <algorithm>
#include "Vtb_shell.h"
Vtb_shell*t; long hs8=0; std::vector<uint8_t> im(700*330*3,0); int px=0,py=0; bool pph=0;
#define S(x) t->rootp->tb_shell__DOT__core__DOT__soc__DOT__##x
// ---- an SD card (SDHC) on SPI
std::vector<uint8_t> sd; long sd_rd=0, sd_wr=0;
struct Card { int bit=0; uint8_t in=0, out=0xFF; std::vector<uint8_t> q; size_t qi=0; uint8_t c[6]; int cn=0; bool acmd=false, idle=true;
	int multi=0; uint32_t lba=0; int wstate=0, wn=0; uint8_t wbuf[514]; bool psck=false;
	static uint16_t crc16(const uint8_t*d,int n){uint16_t c=0;for(int i=0;i<n;i++){c^=d[i]<<8;for(int k=0;k<8;k++)c=c&0x8000?c<<1^0x1021:c<<1;}return c;}
	void block(){ q.push_back(0xFF); q.push_back(0xFE); const uint8_t*d=&sd[(size_t)lba*512]; for(int i=0;i<512;i++)q.push_back(d[i]); uint16_t c=crc16(d,512); q.push_back(c>>8); q.push_back(c); sd_rd++; }
	void byte(uint8_t b){
		if(wstate==1){ if(b==0xFE){wstate=2;wn=0;} return; }
		if(wstate==2){ wbuf[wn++]=b; if(wn==514){ memcpy(&sd[(size_t)lba*512],wbuf,512); sd_wr++; q.assign({0x05,0x00,0x00,0xFF}); qi=0; wstate=0; } return; }
		if(cn==0 && (b&0xC0)!=0x40) { if(multi && qi>=q.size()){ q.clear(); qi=0; lba++; block(); } return; }
		c[cn++]=b; if(cn<6) return; cn=0;
		int cmd=c[0]&0x3F; uint32_t arg=c[1]<<24|c[2]<<16|c[3]<<8|c[4]; q.clear(); qi=0; q.push_back(0xFF);
		bool a=acmd; acmd=false;
		if(cmd==12){ multi=0; q.push_back(0xFF); q.push_back(0x00); q.push_back(0xFF); return; }
		multi=0;
		switch(cmd){
		case 0: idle=true; q.push_back(0x01); break;
		case 8: q.insert(q.end(),{0x01,0x00,0x00,0x01,0xAA}); break;
		case 55: acmd=true; q.push_back(idle?0x01:0x00); break;
		case 41: if(a){ idle=false; q.push_back(0x00);} else q.push_back(0x04); break;
		case 58: q.insert(q.end(),{0x00,0xC0,0xFF,0x80,0x00}); break;
		case 17: lba=arg; q.push_back(0x00); block(); break;
		case 18: lba=arg; q.push_back(0x00); block(); multi=1; break;
		case 24: lba=arg; q.push_back(0x00); wstate=1; break;
		default: q.push_back(0x00); } }
	// on each look: sample at SCK's rise, shift out at its fall
	int miso=1;
	void step(bool cs_n,bool sck,bool mosi){
		if(cs_n){ psck=sck; miso=1; return; }
		if(sck&&!psck){ in=in<<1|mosi; bit++; }
		if(!sck&&psck){ if(bit==8){ bit=0; byte(in); out=qi<q.size()?q[qi++]:0xFF; } else out<<=1; miso=out>>7&1; }
		psck=sck; }
} card;
void half(){ t->clk_mem=!t->clk_mem; if(t->clk_mem){ if((hs8&3)==0) t->clk_sys=1; else if((hs8&3)==2) t->clk_sys=0; hs8++; } t->eval(); }
void sysclk(){ for(int i=0;i<8;i++) half();
	card.step(t->sd_cs_n,t->sd_sclk,t->sd_mosi); t->sd_miso=card.miso;
	if(t->ce){ if(!t->hbl&&!t->vbl&&px<700&&py<330){uint8_t*p=&im[(py*700+px)*3];p[0]=t->r<<2;p[1]=t->g<<2;p[2]=t->b<<2;} if(!t->hbl) px++; }
	if(t->hbl&&!pph){ if(px>0) py++; px=0; } pph=t->hbl; }
int main(int argc,char**argv){
	const char*out=argv[1]; int frames=atoi(argv[2]), every=atoi(argv[3]); const char*img=argv[4];
	{ FILE*f=fopen(img,"rb"); if(!f){printf("no image\n");return 1;} fseek(f,0,SEEK_END); long n=ftell(f); fseek(f,0,SEEK_SET); sd.resize(n); fread(sd.data(),1,n,f); fclose(f); }
	struct K{int f,row,bit,hold;}; std::vector<K> keys; const char*wavn=0; for(int i=5;i<argc;i++){ if(argv[i][0]=='@'){K k; sscanf(argv[i],"@%d:%d.%d+%d",&k.f,&k.row,&k.bit,&k.hold); keys.push_back(k);} else if(!strncmp(argv[i],"snd=",4)) wavn=argv[i]+4; }
	FILE*wav=wavn?fopen(wavn,"wb"):0; uint8_t kb[8]={0,0,0,0,0,0,0,0};
	t=new Vtb_shell; t->reset=1; t->sd_miso=1; for(int i=0;i<40;i++)sysclk(); t->reset=0;
	int fr=0; bool pv=0; long clk=0, runclk=-1; uint32_t pcfg=0xFFFFFFFF, ppost=0; long lastp=0;
	while(fr<frames && clk<6000000000L){
		{ uint8_t col=0x7F; for(int r=0;r<8;r++) if(!((t->krow_n>>r)&1)) col&=~kb[r]; t->kcol_n=col; }
		sysclk(); clk++;
		if(wav&&runclk>=0&&clk%448==0){int16_t w=t->pcm;fwrite(&w,2,1,wav);}
		uint32_t cfg=t->d_cfg, post=t->d_post;
		if((cfg^pcfg)&0x000C0001){ printf("[%.3f s] core_cfg %08x (run %d cold %d) cfg9 %05x mask1 %02x mask2 %02x, SD blocks read %ld written %ld\n",clk/21525000.0,cfg,cfg&1,cfg>>19&1,(unsigned)t->d_cfg9,(unsigned)(t->d_cfg8>>24),(unsigned)(t->d_cfg5>>24),sd_rd,sd_wr); fflush(stdout); pcfg=cfg; if((cfg&1)&&runclk<0)runclk=clk; }
		if(post!=ppost && post<0x80){ printf("[%.3f s] POST %02x\n",clk/21525000.0,post); fflush(stdout); } ppost=post;
		if(runclk<0 && clk%10762500==0){ printf("[%.1f s] waiting: SD blocks read %ld written %ld, card lba %u\n",clk/21525000.0,sd_rd,sd_wr,card.lba); fflush(stdout); }
		if(t->d_trap){ printf("control CPU trapped at %.3f s\n",clk/21525000.0); break; }
		if(t->vs&&!pv){
			if(runclk>=0){ if(fr%every==0||fr==frames-1){char n[200];sprintf(n,"%s_%04d.ppm",out,fr);FILE*f=fopen(n,"wb");fprintf(f,"P6\n700 330\n255\n");fwrite(im.data(),1,im.size(),f);fclose(f);} fr++; }
			py=0; std::fill(im.begin(),im.end(),0);
			memset(kb,0,8); for(auto&k:keys) if(fr>=k.f&&fr<k.f+k.hold) kb[k.row]|=1<<k.bit; }
		pv=t->vs; }
	printf("keys: rows 0-3 %08x 4-7 %08x\n",t->d_k3,t->d_k4); printf("ended at %.3f s: frames run %d, SRAM rule breaks %u, SD blocks read %ld written %ld, osd %d\n",clk/21525000.0,fr,t->bad,sd_rd,sd_wr,(int)t->d_osd);
	if(wav)fclose(wav);
	{ std::string o=std::string(img)+".after"; FILE*f=fopen(o.c_str(),"wb"); fwrite(sd.data(),1,sd.size(),f); fclose(f); }
	return 0; }
