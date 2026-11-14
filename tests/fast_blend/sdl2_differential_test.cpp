#include <SDL2/SDL.h>
#define SDL2_FAST_ALPHA_LOG(...) do { printf("   [log] "); printf(__VA_ARGS__); printf("\n"); } while (0)
#include "../../graphic/sdl2_fast_alpha.h"
#include <cstdio>
#include <cstdlib>
static unsigned rnd(){ static unsigned s=987654321u; s=s*1664525u+1013904223u; return s>>8; }
int main(){
  struct F{ const char*n; Uint32 f; } fmts[]={{"ARGB8888",SDL_PIXELFORMAT_ARGB8888},{"ABGR8888",SDL_PIXELFORMAT_ABGR8888},{"RGBA8888",SDL_PIXELFORMAT_RGBA8888},{"BGRA8888",SDL_PIXELFORMAT_BGRA8888},{"RGB888 (XRGB, no alpha lane)",SDL_PIXELFORMAT_RGB888},{"BGR888 (XBGR)",SDL_PIXELFORMAT_BGR888}};
  int total_bad=0;
  for(auto &fm: fmts){
    long cases=0, handled=0, lane_over=0, rect_diff=0, table_diff=0, table_used=0; int worst=0; long hist[8]={0};
    for(int it=0; it<60000; it++){
      SDL_Surface *src=SDL_CreateRGBSurfaceWithFormat(0,4+rnd()%36,4+rnd()%36,32,fm.f);
      SDL_Surface *a=SDL_CreateRGBSurfaceWithFormat(0,8+rnd()%50,8+rnd()%50,32,fm.f);
      SDL_Surface *b=SDL_CreateRGBSurfaceWithFormat(0,a->w,a->h,32,fm.f);
      SDL_Surface *c=SDL_CreateRGBSurfaceWithFormat(0,a->w,a->h,32,fm.f);
      bool has_alpha_lane = src->format->Amask!=0; int per_pixel_mode=rnd()%3; // 0: all opaque, 1: some, 2: many
      Uint32 key=SDL_MapRGB(src->format,255,0,255);
      for(int y=0;y<src->h;y++) for(int x=0;x<src->w;x++){
        Uint32 p; unsigned r=rnd();
        if(r%5==0) p=key;
        else if(has_alpha_lane && per_pixel_mode && (rnd()%(per_pixel_mode==1?9:2)==0)) p=SDL_MapRGBA(src->format,rnd()&255,rnd()&255,rnd()&255,rnd()&255);
        else p=SDL_MapRGB(src->format,rnd()&255,rnd()&255,rnd()&255);
        ((Uint32*)((Uint8*)src->pixels+y*src->pitch))[x]=p; }
      for(int y=0;y<a->h;y++) for(int x=0;x<a->w;x++){ Uint32 p=SDL_MapRGBA(a->format,rnd()&255,rnd()&255,rnd()&255,(rnd()%4==0)?(rnd()&255):255); ((Uint32*)((Uint8*)a->pixels+y*a->pitch))[x]=p; ((Uint32*)((Uint8*)b->pixels+y*b->pitch))[x]=p; ((Uint32*)((Uint8*)c->pixels+y*c->pitch))[x]=p; }
      bool use_key=rnd()%2; SDL_SetColorKey(src,use_key?SDL_TRUE:SDL_FALSE,key);
      SDL_SetSurfaceBlendMode(src,SDL_BLENDMODE_BLEND); Uint8 alpha=1+rnd()%254; SDL_SetSurfaceAlphaMod(src,alpha);
      if(rnd()%3==0){ SDL_Rect clip={(int)(rnd()%10)-3,(int)(rnd()%10)-3,(int)(rnd()%40),(int)(rnd()%40)}; SDL_SetClipRect(a,&clip); SDL_SetClipRect(b,&clip); SDL_SetClipRect(c,&clip); }
      bool has_src=rnd()%3==0; SDL_Rect sr={(int)(rnd()%50)-10,(int)(rnd()%50)-10,(int)(rnd()%45),(int)(rnd()%45)};
      SDL_Rect d1={(int)(rnd()%90)-30,(int)(rnd()%90)-30,0,0}, d2=d1, d3=d1, s1=sr, s2=sr, s3=sr;
      SDL_BlitSurface(src,has_src?&s1:NULL,a,&d1);
      Uint8 al; sdl2_fast_alpha::FormatInfo info;
      bool ok=sdl2_fast_alpha::eligible(src,b,&d2,al,info);
      if(!ok){ fprintf(stderr,"not eligible?\n"); return 2; }
      sdl2_fast_alpha::blit_core(src,has_src?&s2:NULL,b,&d2,al,info);
      { int mode=rnd()%4; // 0: table valid, 1: key changed after registering (table stale), 2: other pixels (stale), 3: unregistered
        bool reg=sdl2_fast_alpha::register_static(src);
        if(mode==1){ SDL_SetColorKey(src,SDL_TRUE,SDL_MapRGB(src->format,1,2,3)); SDL_SetColorKey(src,use_key?SDL_TRUE:SDL_FALSE,key); }
        if(mode==3) sdl2_fast_alpha::unregister_static(src);
        Uint8 al3; sdl2_fast_alpha::FormatInfo i3;
        sdl2_fast_alpha::eligible(src,c,&d3,al3,i3);
        sdl2_fast_alpha::blit_core(src,has_src?&s3:NULL,c,&d3,al3,i3);
        if(reg && use_key && mode!=3) table_used++;
        if(d3.x!=d2.x||d3.y!=d2.y||d3.w!=d2.w||d3.h!=d2.h) table_diff++;
        for(int y=0;y<b->h;y++) for(int x=0;x<b->w;x++) if(((Uint32*)((Uint8*)b->pixels+y*b->pitch))[x]!=((Uint32*)((Uint8*)c->pixels+y*c->pitch))[x]) table_diff++;
        sdl2_fast_alpha::unregister_static(src);
      }
      cases++; handled++;
      if(d1.x!=d2.x||d1.y!=d2.y||d1.w!=d2.w||d1.h!=d2.h) rect_diff++;
      for(int y=0;y<a->h;y++) for(int x=0;x<a->w;x++){
        Uint32 pa=((Uint32*)((Uint8*)a->pixels+y*a->pitch))[x], pb=((Uint32*)((Uint8*)b->pixels+y*b->pitch))[x];
        for(int sh=0;sh<32;sh+=8){ if(((info.keep>>sh)&0xFF)==0xFF) continue; int df=abs((int)((pa>>sh)&255)-(int)((pb>>sh)&255)); if(df>worst) worst=df; if(df<8) hist[df]++; if(df>2) lane_over++; } }
      SDL_FreeSurface(src); SDL_FreeSurface(a); SDL_FreeSurface(b); SDL_FreeSurface(c);
    }
    printf("%-30s %ld blits | geometry (dstrect) differences: %ld | lanes off by more than 2: %ld | largest difference: %d | diff 0:%ld 1:%ld 2:%ld\n",fm.n,handled,rect_diff,lane_over,worst,hist[0],hist[1],hist[2]);
    printf("   static-layer table (%ld blits used it): differences to the plain scan: %ld\n",table_used,table_diff);
    total_bad+=lane_over+rect_diff+table_diff;
    // the self-check used on the device
    printf("   self-check on this format: %s\n", sdl2_fast_alpha::checked_ok(fm.f)?"passed":"FAILED");
  }
  return total_bad?1:0;
}
