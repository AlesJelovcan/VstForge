#include "../Source/PedalEngine.h"
#include <cstdio>
#include <memory>
int main(){
  const int SR=48000;
  auto run = [&](bool trails){
    auto e = std::make_unique<pedal::Engine>();
    for (int m=0;m<pedal::kNumModules;++m) e->params[pedal::kOnParam[m]]=0;
    e->params[pedal::pDelayOn]=1; e->params[pedal::pTrails]=trails; e->params[pedal::pDlFeedback]=0.6f; e->params[pedal::pDlTime]=200;
    e->prepare(SR,256);
    std::vector<float> L(SR*2,0.f),R(SR*2,0.f); L[100]=R[100]=1.0f;
    for(int i=0;i<SR*2;i+=256){ if(i>=SR/2) e->params[pedal::pDelayOn]=0; e->process(&L[i],&R[i],256,120);}  // switch off at 0.5 s
    double tail=0; for(int i=SR*3/4;i<SR*2;++i) tail+=L[i]*L[i];
    printf("delay switched off at 0.5s, trails=%d -> energy after 0.75s: %.6f\n", trails, tail);
  };
  run(true); run(false);
  // reorder: reverb before delay vs after; and click check on toggling a modulation pedal
  auto e = std::make_unique<pedal::Engine>();
  std::array<int,pedal::kNumModules> o = pedal::kDefaultOrder; std::swap(o[9], o[10]); e->setOrder(o);
  auto got = e->getOrder(); printf("order after swap: slot9=%d (reverb=%d) slot10=%d (delay=%d)\n", got[9], pedal::mReverb, got[10], pedal::mDelay);
  for (int m=0;m<pedal::kNumModules;++m) e->params[pedal::kOnParam[m]]=0;
  e->prepare(SR,256);
  std::vector<float> L(SR,0.f),R(SR,0.f); for(int i=0;i<SR;++i) L[i]=R[i]=0.3f*std::sin(2*3.14159f*220*i/SR);
  for(int i=0;i<SR;i+=256){ e->params[pedal::pRotaryOn] = (i/4800)%2; e->process(&L[i],&R[i],std::min(256,SR-i),120);}  // toggle every 100 ms
  float maxJump=0; for(int i=1;i<SR;++i) maxJump=std::max(maxJump,std::abs(L[i]-L[i-1]));
  printf("rotary toggled 10x on a 220 Hz sine: biggest sample-to-sample jump %.3f (sine alone ~0.009)\n", maxJump);
}
