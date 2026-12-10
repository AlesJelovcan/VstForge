#include "../Source/PedalEngine.h"
#include <cstdio>
#include <memory>
#include <vector>
// stand-in for TONE3000: a linear (or driven) "amp" with 100 samples of latency
struct DummyAmp : pedal::LoopHost
{
    int lat = 100; bool drive = false;
    std::vector<float> bl = std::vector<float> (lat, 0.0f), br = std::vector<float> (lat, 0.0f); size_t pos = 0;
    bool processLoop (float* L, float* R, int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float l = drive ? std::tanh (L[i] * 5.0f) * 0.3f : L[i], r = drive ? std::tanh (R[i] * 5.0f) * 0.3f : R[i];
            L[i] = bl[pos]; R[i] = br[pos]; bl[pos] = l; br[pos] = r; pos = (pos + 1) % (size_t) lat;
        }
        return true;
    }
    int loopLatency() override { return lat; }
};
const int SR = 48000;
static void impulse (const char* what, bool withHost, bool on, float mix, bool phase)
{
    auto e = std::make_unique<pedal::Engine>();
    DummyAmp amp;
    if (withHost) e->setLoopHost (&amp);
    for (int m = 0; m < pedal::kNumModules; ++m) e->params[pedal::kOnParam[m]] = 0;
    e->params[pedal::pLoopOn] = on; e->params[pedal::pLpMix] = mix; e->params[pedal::pLpPhase] = phase;
    e->prepare (SR, 256);
    std::vector<float> L (4096, 0.0f), R (4096, 0.0f); L[10] = R[10] = 1.0f;
    for (int i = 0; i < 4096; i += 256) e->process (&L[i], &R[i], 256, 120);
    int peaks = 0; int at = -1; float mx = 0;
    for (int i = 0; i < 4096; ++i) { if (std::abs (L[i]) > 0.01f) { ++peaks; at = i; } mx = std::max (mx, std::abs (L[i])); }
    printf ("%-44s reported latency %3d | non-zero samples %d, at %d, height %.2f\n", what, e->latency(), peaks, at - 10, mx);
}
int main()
{
    impulse ("no plugin loaded", false, true, 1.0f, false);
    impulse ("plugin, loop on, mix 100%", true, true, 1.0f, false);
    impulse ("plugin, loop on, mix 50% (clean + amp)", true, true, 0.5f, false);
    impulse ("plugin, loop on, mix 50%, phase flipped", true, true, 0.5f, true);
    impulse ("plugin, loop OFF", true, false, 1.0f, false);

    // toggling the loop on and off on a sine: no clicks
    auto e = std::make_unique<pedal::Engine>();
    DummyAmp amp; amp.drive = true; e->setLoopHost (&amp);
    for (int m = 0; m < pedal::kNumModules; ++m) e->params[pedal::kOnParam[m]] = 0;
    e->params[pedal::pLpMix] = 1; e->prepare (SR, 256);
    std::vector<float> L (SR), R (SR);
    for (int i = 0; i < SR; ++i) L[i] = R[i] = 0.05f * std::sin (2 * M_PI * 110 * i / SR);
    for (int i = 0; i < SR; i += 256) { e->params[pedal::pLoopOn] = (i / 4800) % 2; e->process (&L[i], &R[i], std::min (256, SR - i), 120); }
    float jump = 0; for (int i = 1; i < SR; ++i) jump = std::max (jump, std::abs (L[i] - L[i - 1]));
    printf ("loop toggled 10x (clean 0.05 sine <-> driven amp 0.3): biggest sample step %.3f\n", jump);
}
