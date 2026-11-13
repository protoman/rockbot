#include <cstdio>
#include <SDL3/SDL.h>
#define SDL3_FAST_ALPHA_LOG(...) do { printf("   [log] "); printf(__VA_ARGS__); printf("\n"); } while (0)
#include "../../graphic/sdl3_fast_alpha.h"
#include <cstdio>
#include <cstdlib>
static unsigned rnd(){ static unsigned s=987654321u; s=s*1664525u+1013904223u; return s>>8; }
int main(){
  struct F{ const char*n; SDL_PixelFormat f; } fmts[]={{"ARGB8888",SDL_PIXELFORMAT_ARGB8888},{"ABGR8888",SDL_PIXELFORMAT_ABGR8888},{"RGBA8888",SDL_PIXELFORMAT_RGBA8888},{"BGRA8888",SDL_PIXELFORMAT_BGRA8888},{"XRGB8888 (no alpha lane)",SDL_PIXELFORMAT_XRGB8888},{"XBGR8888",SDL_PIXELFORMAT_XBGR8888}};
  int total_bad=0;
  for(auto &fm: fmts){
    long handled=0, lane_over=0; int worst=0; long h0=0,h1=0,h2=0;
    for(int it=0; it<60000; it++){
      SDL_Surface *src=SDL_CreateSurface(4+rnd()%36,4+rnd()%36,fm.f);
      SDL_Surface *a=SDL_CreateSurface(8+rnd()%50,8+rnd()%50,fm.f);
      SDL_Surface *b=SDL_CreateSurface(a->w,a->h,fm.f);
      const SDL_PixelFormatDetails *det=SDL_GetPixelFormatDetails(fm.f);
      bool has_alpha_lane = det->Amask!=0; int per_pixel_mode=rnd()%3;
      Uint32 key=SDL_MapSurfaceRGB(src,255,0,255);
      for(int y=0;y<src->h;y++) for(int x=0;x<src->w;x++){
        Uint32 p; unsigned r=rnd();
        if(r%5==0) p=key;
        else if(has_alpha_lane && per_pixel_mode && (rnd()%(per_pixel_mode==1?9:2)==0)) p=SDL_MapSurfaceRGBA(src,rnd()&255,rnd()&255,rnd()&255,rnd()&255);
        else p=SDL_MapSurfaceRGB(src,rnd()&255,rnd()&255,rnd()&255);
        ((Uint32*)((Uint8*)src->pixels+y*src->pitch))[x]=p; }
      for(int y=0;y<a->h;y++) for(int x=0;x<a->w;x++){ Uint32 p=SDL_MapSurfaceRGBA(a,rnd()&255,rnd()&255,rnd()&255,(rnd()%4==0)?(rnd()&255):255); ((Uint32*)((Uint8*)a->pixels+y*a->pitch))[x]=p; ((Uint32*)((Uint8*)b->pixels+y*b->pitch))[x]=p; }
      bool use_key=rnd()%2; SDL_SetSurfaceColorKey(src,use_key,key);
      SDL_SetSurfaceBlendMode(src,SDL_BLENDMODE_BLEND); Uint8 alpha=1+rnd()%254; SDL_SetSurfaceAlphaMod(src,alpha);
      if(rnd()%3==0){ SDL_Rect clip={(int)(rnd()%10)-3,(int)(rnd()%10)-3,(int)(rnd()%40),(int)(rnd()%40)}; SDL_SetSurfaceClipRect(a,&clip); SDL_SetSurfaceClipRect(b,&clip); }
      bool has_src=rnd()%3==0; SDL_Rect sr={(int)(rnd()%50)-10,(int)(rnd()%50)-10,(int)(rnd()%45),(int)(rnd()%45)};
      SDL_Rect d1={(int)(rnd()%90)-30,(int)(rnd()%90)-30,0,0};
      SDL_BlitSurface(src,has_src?&sr:NULL,a,&d1);
      Uint8 al; sdl3_fast_alpha::FormatInfo info;
      if(!sdl3_fast_alpha::eligible(src,b,&d1,al,info)){ fprintf(stderr,"not eligible?\n"); return 2; }
      sdl3_fast_alpha::blit_core(src,has_src?&sr:NULL,b,&d1,al,info);
      handled++;
      for(int y=0;y<a->h;y++) for(int x=0;x<a->w;x++){
        Uint32 pa=((Uint32*)((Uint8*)a->pixels+y*a->pitch))[x], pb=((Uint32*)((Uint8*)b->pixels+y*b->pitch))[x];
        for(int sh=0;sh<32;sh+=8){ if(((info.keep>>sh)&0xFF)==0xFF) continue; int df=abs((int)((pa>>sh)&255)-(int)((pb>>sh)&255)); if(df>worst) worst=df; if(df==0)h0++; else if(df==1)h1++; else if(df==2)h2++; if(df>2) lane_over++; } }
      SDL_DestroySurface(src); SDL_DestroySurface(a); SDL_DestroySurface(b);
    }
    printf("%-26s %ld blits | lanes off by more than 2: %ld | largest difference: %d | diff 0:%ld 1:%ld 2:%ld\n",fm.n,handled,lane_over,worst,h0,h1,h2);
    total_bad+=lane_over;
    printf("   self-check on this format: %s\n", sdl3_fast_alpha::checked_ok(fm.f)?"passed":"FAILED");
  }
  return total_bad?1:0;
}
