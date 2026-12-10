// Host check of dc_blocker.h: g++ -std=c++17 -I . hosttest/dc_blocker_test.cpp && ./a.out
#include <initializer_list>
#include "dc_blocker.h"
#include <cstdio>
#include <cmath>
int main(){
  // constant DC of 800 raw units: old filter vs new
  int32_t od=0, nd=0; int oy=0, ny=0;
  for(int i=0;i<200000;i++){ int raw=800; od+=(raw-od)>>10; oy=(raw-od)*2; ny=DcBlocker::process2x(nd,raw);}
  printf("DC=800 after 4.5 s: old out=%d (residual %d raw)  new out=%d\n",oy,oy/2,ny);
  // step response time constant: time for new to fall to 1/e of 4000
  nd=0; int t=0; for(;t<100000;t++){ int y=DcBlocker::process2x(nd,4000)/2; if(y<=4000/2.718) break;} printf("new: 1/e after %d samples -> fc=%.1f Hz\n",t,44100.0/(2*M_PI*t));
  // gain at 440 Hz and 100 Hz
  for(double f: {20.0,100.0,440.0}){ int32_t d=0; double mx=0; for(int i=0;i<88200;i++){ int raw=(int)lrint(3000*sin(2*M_PI*f*i/44100.0)); double y=DcBlocker::process2x(d,raw)/2.0; if(i>44100&&fabs(y)>mx)mx=fabs(y);} printf("%6.0f Hz gain %.3f\n",f,mx/3000);}
  // extreme: max raw, no overflow
  int32_t d=0; int y=0; for(int i=0;i<1000;i++) y=DcBlocker::process2x(d,15500); printf("max-raw step out=%d (x2 of %d)\n",y,15500);
}
