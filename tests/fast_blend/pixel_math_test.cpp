#include "../../graphic/fast_blend.h"
#include <cstdio>
#include <cstdlib>
struct Fmt { const char *name; uint32_t r,g,b; int rs,gs,bs; int rb,gb,bb; };
static int ch(uint16_t p,int shift,int bits){ return (p>>shift)&((1<<bits)-1); }
int main(){
  Fmt fmts[]={{"RGB565",0xF800,0x07E0,0x001F,11,5,0,5,6,5},{"BGR565",0x001F,0x07E0,0xF800,0,5,11,5,6,5},{"RGB555",0x7C00,0x03E0,0x001F,10,5,0,5,5,5}};
  srand(12345); long bad=0,total=0;
  for(auto&f:fmts){
    uint32_t m=fast_blend::spread_mask(f.r,f.g,f.b);
    if(!m){printf("%s: no mask!\n",f.name);return 1;}
    long fbad=0;
    for(int n=0;n<2000000;n++){
      uint16_t s=rand()&0xFFFF,d=rand()&0xFFFF; if(!strcmp(f.name,"RGB555")){s&=0x7FFF;d&=0x7FFF;}
      uint32_t a=1+rand()%31;
      uint16_t out=fast_blend::blend_pixel(s,d,m,a);
      int sh[3]={f.rs,f.gs,f.bs}, bi[3]={f.rb,f.gb,f.bb};
      for(int c=0;c<3;c++){
        int sc=ch(s,sh[c],bi[c]), dc=ch(d,sh[c],bi[c]);
        int ref=(sc*(int)a+dc*(32-(int)a))>>5;
        if(ch(out,sh[c],bi[c])!=ref){fbad++;break;}
      }
      total++;
    }
    printf("%s: mask 0x%08X, %ld mismatches in 2000000 random blends\n",f.name,m,fbad); bad+=fbad;
  }
  // an unsupported layout must be refused
  printf("ARGB4444-like layout refused: %s\n", fast_blend::spread_mask(0x0F00,0x00F0,0x000F)==0?"yes":"NO");
  // colour key row
  uint16_t src[6]={0xF81F,0x1234,0xF81F,0xFFFF,0x0000,0xF81F}, dst[6]={0,0,0,0,0,0};
  fast_blend::blend_row(dst,src,6,fast_blend::spread_mask(0xF800,0x07E0,0x001F),16,true,0xF81F);
  printf("keyed pixels untouched: %s\n",(dst[0]==0&&dst[2]==0&&dst[5]==0)?"yes":"NO");
  printf("half blend of white over black: 0x%04X (expect 0x7BEF)\n",dst[3]);
  return bad?1:0;
}
