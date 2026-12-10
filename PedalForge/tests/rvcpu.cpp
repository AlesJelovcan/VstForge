#ifndef ENGINE
#define ENGINE "../Source/PedalEngine.h"   // -DENGINE='"reference/reverb_v1/PedalEngine.h"' measures the old reverb
#endif
#include ENGINE
#include <chrono>
#include <cstdio>
#include <memory>
#include <vector>
int main()
{
    for (int type : { 1, 4, 6, 10, 12 })
    {
        auto e = std::make_unique<pedal::Engine>();
        for (int m = 0; m < pedal::kNumModules; ++m) e->params[pedal::kOnParam[m]] = 0;
        e->params[pedal::pReverbOn] = 1; e->params[pedal::pRvMode] = (float) type;
        e->prepare (48000, 256);
        std::vector<float> L (256), R (256);
        const int blocks = 48000 * 10 / 256;
        auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < blocks; ++b) { for (int i = 0; i < 256; ++i) L[i] = R[i] = 0.1f * std::sin (i * 0.05f); e->process (L.data(), R.data(), 256, 120); }
        const double s = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        printf ("type %2d: %.2f%% of one core\n", type, 100.0 * s / 10.0);
    }
}
