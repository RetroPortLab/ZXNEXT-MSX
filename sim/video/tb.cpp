// video_msx.v alone: a V9958-shaped picture in, the output's frame measured
#include <vector>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include "Vvideo_msx.h"
#include "Vvideo_msx___024root.h"
#define V(x) t->rootp->video_msx__DOT__##x
int main(int argc,char**argv){
	int m720=atoi(argv[1]), border=atoi(argv[2])&1, a43=atoi(argv[3]), lines=argc>4?atoi(argv[4]):262, frames=argc>5?atoi(argv[5]):7; const char*out=argc>6?argv[6]:0;
	Vvideo_msx*t=new Vvideo_msx; t->mode720=m720; t->border=border; t->aspect43=a43; t->rst=1; t->pos=0; t->pal576=atoi(argv[2])>>1;
	// times in femtoseconds: clk_sys 21.525 MHz, clk_pix 27, clk_vid 27 or 74.25
	double ps=1e9/21.525/2, pp=1e9/27.0/2, pv=m720?1e9/74.25/2:pp; double ts=0,tp=1.7,tv=m720?3.1:1.7;
	long sc=0; int W=m720?1280:720, H=m720?720:576; std::vector<uint8_t> im(W*H*3,0);
	long vclk=0, hlen=0, lastlen=-1, fl=0, flen=0; int ox=0, oy=0, fr=0; bool phs=0, pvs=0, pde=0; std::vector<long> lens; long fstart=0; int first_de_x=-1,last_de_x=-1, de_lines=0; bool line_de=0;
	int picx0=99999,picx1=-1,picy0=99999,picy1=-1;
	while(fr<frames){
		double m=std::min(ts,std::min(tp,tv));
		if(ts==m){ t->clk_sys=!t->clk_sys; ts+=ps; if(t->clk_sys){
			long c=sc%1368, l=(sc/1368)%lines; sc++;
			t->hs_in=c<100; t->vs_in=l<3; t->hbl_in=!(c>=199&&c<199+1166); t->vbl_in=!(l>=16&&l<16+242); t->ce_pix=(c&1)==1;
			int x=(c-199)/2, y=l-16; bool edge=x==0||x==582||y==0||y==241, win=x>=36&&x<548&&y>=15&&y<227, wedge=win&&(x==36||x==547||y==15||y==226);
			t->r_in=edge?63:wedge?0:win?(x&63):8; t->g_in=edge?0:wedge?63:win?(y&63):8; t->b_in=edge?0:wedge?0:win?((x^y)&1?40:20):24;
			if(sc>2000) t->rst=0; } }
		if(!m720){ if(tp==m){ t->clk_pix=!t->clk_pix; t->clk_vid=t->clk_pix; tp+=pp; tv=tp; } }
		else { if(tp==m){ t->clk_pix=!t->clk_pix; tp+=pp; } if(tv==m){ t->clk_vid=!t->clk_vid; tv+=pv; } }
		t->eval();
		static bool pcv=0; bool cv=t->clk_vid; if(cv&&!pcv){
			bool de=V(h_de), hs=m720?V(h_hs):!V(h_hs), vs=m720?V(h_vs):!V(h_vs); uint32_t rgb=V(h_rgb);
			vclk++; hlen++; flen++;
			if(hs&&!phs){ lens.push_back(hlen); hlen=0; ox=-1; if(line_de){ oy++; de_lines++; } line_de=0; }
			if(de){ if(!line_de){ line_de=1; ox=0; } if(fr==frames-1&&ox<W&&oy<H){ uint8_t*p=&im[(oy*W+ox)*3]; p[0]=rgb>>16;p[1]=rgb>>8;p[2]=rgb; if((rgb>>16&255)>200&&(rgb>>8&255)<60){ if(ox<picx0)picx0=ox; if(ox>picx1)picx1=ox; if(oy<picy0)picy0=oy; if(oy>picy1)picy1=oy; } } ox++; }
			if(vs&&!pvs){ long mn=1e9,mx=0,odd=0; for(long x:lens){ if(x<mn)mn=x; if(x>mx)mx=x; } long nom=m720?1573:858; if(lens.size()>2){lens.erase(lens.begin());} for(long x:lens) if(x!=nom) odd++;
				printf("frame %d: %ld clocks (%.4f ms), %zu lines, lengths %ld..%ld (%ld not %ld), %d lines with picture\n",fr,flen,flen*pv*2/1e6,lens.size(),mn,mx,odd,nom,de_lines);
				lens.clear(); flen=0; fr++; oy=0; de_lines=0; }
			phs=hs; pvs=vs; }
		pcv=cv; }
	printf("MSX frame: %.4f ms.  Red frame (the border's edge) on the output: x %d..%d, y %d..%d of %dx%d\n",1368.0*lines*ps*2/1e6,picx0,picx1,picy0,picy1,W,H);
	if(out){FILE*f=fopen(out,"wb");fprintf(f,"P6\n%d %d\n255\n",W,H);fwrite(im.data(),1,im.size(),f);fclose(f);}
	return 0; }
