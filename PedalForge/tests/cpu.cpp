#include "../Source/PedalEngine.h"
#include <chrono>
#include <cstdio>
#include <memory>
int main(){
  const int SR=48000; auto e = std::make_unique<pedal::Engine>();
  for (int m=0;m<pedal::kNumModules;++m) e->params[pedal::kOnParam[m]]=0;
  e->params[pedal::pHmOn]=1; e->params[pedal::pHmV2]=11; e->prepare(SR,128);
  std::vector<float> L(128),R(128); double ph=0;
  auto t0=std::chrono::steady_clock::now();
  const int secs=20;
  for(int b=0;b<secs*SR/128;++b){ for(int i=0;i<128;++i){ ph+=55.0/SR; L[i]=R[i]=0.3f*(float)std::sin(2*M_PI*ph)+0.1f*(float)std::sin(6*M_PI*ph);} e->process(L.data(),R.data(),128,120);}
  const double s=std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count();
  printf("harmonizer (2 voices, low A1 note): %.1f%% of one CPU core in real time\n", 100*s/secs);
}
