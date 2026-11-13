// scale_nearest_int against SDL's own nearest-neighbour stretch (SDL_SoftStretch) on random images (needs libsdl2-dev)
#include <SDL2/SDL.h>
#include "../../graphic/fast_blend.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
int main(){
  srand(4242); long cases=0,bad=0;
  for(int bits: {16,32}){
    Uint32 fmt= bits==16? SDL_PIXELFORMAT_RGB565 : SDL_PIXELFORMAT_ARGB8888;
    for(int it=0; it<3000; it++){
      int w=1+rand()%60, h=1+rand()%60, f=1+rand()%5;
      int dw=w*f+rand()%40, dh=h*f+rand()%40, dx=rand()%(dw-w*f+1), dy=rand()%(dh-h*f+1);
      SDL_Surface *s=SDL_CreateRGBSurfaceWithFormat(0,w,h,bits,fmt), *a=SDL_CreateRGBSurfaceWithFormat(0,dw,dh,bits,fmt), *b=SDL_CreateRGBSurfaceWithFormat(0,dw,dh,bits,fmt);
      for(int i=0;i<s->h*s->pitch;i++) ((Uint8*)s->pixels)[i]=rand();
      for(int i=0;i<a->h*a->pitch;i++){ Uint8 v=rand(); ((Uint8*)a->pixels)[i]=v; ((Uint8*)b->pixels)[i]=v; }
      SDL_Rect r={dx,dy,w*f,h*f}; SDL_SoftStretch(s,NULL,a,&r);
      bool ok=fast_blend::scale_nearest_int((const Uint8*)s->pixels,s->pitch,w,h,bits/8,(Uint8*)b->pixels,b->pitch,dw,dh,dx,dy,f);
      cases++;
      if(!ok){ bad++; }
      else for(int y=0;y<dh;y++) if(memcmp((Uint8*)a->pixels+y*a->pitch,(Uint8*)b->pixels+y*b->pitch,dw*bits/8)!=0){ bad++; break; }
      SDL_FreeSurface(s); SDL_FreeSurface(a); SDL_FreeSurface(b);
    }
  }
  // a rectangle that does not fit must be refused
  Uint8 px[16]={0}; printf("refuses a rectangle outside the destination: %s\n", fast_blend::scale_nearest_int(px,8,2,2,4,px,8,3,3,0,0,2)?"NO":"yes");
  printf("%ld random enlargements (16/32-bit, factors 1-5, any offset) compared with SDL_SoftStretch: %ld differences\n",cases,bad);
  return bad?1:0;
}
