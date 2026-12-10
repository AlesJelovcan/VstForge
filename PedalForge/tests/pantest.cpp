#include "../Source/PedalEngine.h"
#include <cstdio>
#include <memory>
int main(){
  const int SR=48000;
  struct T{const char* n; int on; int pan; int mixp; float mixv;};
  T tests[]={{"Delay",pedal::pDelayOn,pedal::pDlPan,pedal::pDlMix,1},{"Reverb",pedal::pReverbOn,pedal::pRvPan,pedal::pRvMix,1},
             {"Chorus",pedal::pChorusOn,pedal::pChPan,pedal::pChMix,1},{"Flanger",pedal::pFlangerOn,pedal::pFlPan,pedal::pFlMix,1},
             {"Phaser",pedal::pPhaserOn,pedal::pPhPan,pedal::pPhMix,1},{"Rotary",pedal::pRotaryOn,pedal::pRtPan,pedal::pRtMix,1},
             {"Tremolo",pedal::pTremOn,pedal::pTrPan,-1,0}};
  for(auto& t:tests){
    printf("%-8s", t.n);
    for(float pan : {-1.f, 0.f, 1.f}){
      auto e=std::make_unique<pedal::Engine>();
      for(int m=0;m<pedal::kNumModules;++m) e->params[pedal::kOnParam[m]]=0;
      e->params[t.on]=1; e->params[t.pan]=pan; if(t.mixp>=0) e->params[t.mixp]=t.mixv;
      e->prepare(SR,256);
      std::vector<float> L(SR*2),R(SR*2); double ph=0; uint32_t r=1;
      for(int i=0;i<SR;++i){ ph+=220.0/SR; r^=r<<13;r^=r>>17;r^=r<<5; float x=0.2f*(float)std::sin(2*M_PI*ph)*(i%12000<3000?1.f:0.f)+0.02f*(float)(int32_t)r/2147483648.f; L[i]=R[i]=x; }
      for(int i=0;i<SR*2;i+=256) e->process(&L[i],&R[i],256,120);
      double el=0,er=0; for(int i=SR/2;i<SR*2;++i){el+=L[i]*L[i];er+=R[i]*R[i];}
      printf("   pan %+.0f: L %5.1f dB  R %5.1f dB", pan, 10*std::log10(el+1e-12), 10*std::log10(er+1e-12));
    }
    printf("\n");
  }
}
