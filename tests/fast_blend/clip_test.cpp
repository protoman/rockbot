#include "../../graphic/fast_blend.h"
#include <cstdio>
#include <cstdlib>
#include <set>
#include <tuple>
int main(){
  srand(777); long bad=0, n=0;
  for(int it=0; it<400000; it++){
    int sw=1+rand()%40, sh=1+rand()%40;
    bool has=rand()%3!=0;
    int rx=rand()%60-20, ry=rand()%60-20, rw=rand()%50, rh=rand()%50;
    int dx=rand()%100-30, dy=rand()%100-30;
    int cx=rand()%20-5, cy=rand()%20-5, cw=1+rand()%80, ch=1+rand()%80;
    // reference: every source pixel inside the srcrect and the source surface, moved by (dx-rx), kept when inside the clip rect
    std::set<std::tuple<int,int,int,int>> ref;
    int x0=has?rx:0, y0=has?ry:0, x1=has?rx+rw:sw, y1=has?ry+rh:sh;
    for(int y=y0;y<y1;y++) for(int x=x0;x<x1;x++){
      if(x<0||y<0||x>=sw||y>=sh) continue;
      int tx=dx+(x-x0), ty=dy+(y-y0);
      if(tx<cx||ty<cy||tx>=cx+cw||ty>=cy+ch) continue;
      ref.insert(std::make_tuple(x,y,tx,ty));
    }
    fast_blend::BlitArea a; std::set<std::tuple<int,int,int,int>> got;
    if(fast_blend::clip_blit(sw,sh,has,rx,ry,rw,rh,dx,dy,cx,cy,cw,ch,a))
      for(int y=0;y<a.h;y++) for(int x=0;x<a.w;x++) got.insert(std::make_tuple(a.sx+x,a.sy+y,a.dx+x,a.dy+y));
    n++; if(got!=ref) bad++;
  }
  printf("%ld random blits compared pixel by pixel with the reference: %ld differences\n",n,bad);
  return bad?1:0;
}
