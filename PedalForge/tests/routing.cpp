// Routing tests: series default unchanged, Y split dry/dry = unity, crossover sums flat,
// A/B route levels, FX loop latency alignment across paths, stereo detection.
#include "../Source/PedalEngine.h"
#include <cstdio>
#include <memory>
#include <vector>
using namespace pedal;
const int SR = 48000;
struct GainHost : LoopHost   // a "plugin" with 64 samples latency that just passes audio through (x0.5)
{
    std::vector<float> bl = std::vector<float> (64, 0.0f), br = bl; size_t pos = 0;
    bool processLoop (float* L, float* R, int n) override
    { for (int i = 0; i < n; ++i) { const float l = L[i] * 0.5f, r = R[i] * 0.5f; L[i] = bl[pos]; R[i] = br[pos]; bl[pos] = l; br[pos] = r; pos = (pos + 1) % 64; } return true; }
    int loopLatency() override { return 64; }
};
static std::unique_ptr<Engine> fresh()
{
    auto e = std::make_unique<Engine>();
    for (int m = 0; m < kNumModules; ++m) e->params[kOnParam[m]] = 0;
    e->prepare (SR, 256);
    return e;
}
static void run (Engine& e, std::vector<float>& L, std::vector<float>& R)
{ for (size_t i = 0; i + 256 <= L.size(); i += 256) e.process (&L[i], &R[i], 256, 120); }
static int fails = 0;
static void check (bool ok, const char* what) { printf ("%s  %s\n", ok ? "ok  " : "FAIL", what); if (! ok) ++fails; }
int main()
{
    const int N = SR;
    std::vector<float> sig (N);
    for (int i = 0; i < N; ++i) sig[(size_t) i] = 0.3f * std::sin (2 * kPi * 220.0f * i / SR) + 0.2f * std::sin (2 * kPi * 3100.0f * i / SR);

    {   // 1. Y split, both paths dry (an OFF pedal in A) -> identical to input
        auto e = fresh(); Engine::Lanes ln {}; ln[mChorus] = kLaneA; e->setLanes (ln);
        auto L = sig, R = sig; run (*e, L, R);
        float err = 0; for (int i = 0; i < N; ++i) err = std::max (err, std::abs (L[(size_t) i] - sig[(size_t) i]));
        check (err < 1e-5f, "Y split with empty paths is unity");
        check (e->stereoOut[mChorus].load() < 0.001f && e->stereoMerge[0].load() < 0.001f, "mono in stays mono");
    }
    {   // 2. crossover with empty paths: magnitude flat (allpass) at several frequencies
        bool ok = true;
        for (float f : { 100.0f, 400.0f, 500.0f, 700.0f, 2000.0f, 8000.0f })
        {
            auto e = fresh(); e->params[pSpType] = 2; e->params[pSpFreq] = 500;
            Engine::Lanes ln {}; ln[mChorus] = kLaneB; e->setLanes (ln);
            std::vector<float> L (N), R (N);
            for (int i = 0; i < N; ++i) L[(size_t) i] = R[(size_t) i] = 0.5f * std::sin (2 * kPi * f * i / SR);
            run (*e, L, R);
            double ss = 0; for (int i = N / 2; i < N; ++i) ss += (double) L[(size_t) i] * L[(size_t) i]; const float pk = (float) std::sqrt (2.0 * ss / (N / 2));
            printf ("      crossover %5.0f Hz -> %.2f dB\n", f, 20 * std::log10 (pk / 0.5f));
            ok &= std::abs (20 * std::log10 (pk / 0.5f)) < 0.1f;
        }
        check (ok, "crossover bands sum flat");
    }
    {   // 3. A/B route fully to A, chorus on in B only -> chorus must be silent, output = dry
        auto e = fresh(); e->params[pSpType] = 1; e->params[pSpRoute] = -1; e->params[pChorusOn] = 1;
        Engine::Lanes ln {}; ln[mChorus] = kLaneB; ln[mTrem] = kLaneA; e->setLanes (ln);
        auto L = sig, R = sig; run (*e, L, R);
        float err = 0; for (int i = N / 4; i < N; ++i) err = std::max (err, std::abs (L[(size_t) i] - sig[(size_t) i]));
        check (err < 1e-3f, "A/B route to A: path B muted, unity level");
    }
    {   // 4. FX loop (64 samples latency) in path A, dry path B: impulse must arrive once, aligned
        auto e = fresh(); GainHost h; e->setLoopHost (&h); e->params[pLoopOn] = 1; e->params[pLpMix] = 1;
        Engine::Lanes ln {}; ln[mLoop] = kLaneA; ln[mTrem] = kLaneB; e->setLanes (ln);
        e->prepare (SR, 256);
        std::vector<float> L (N), R (N); L[1000] = R[1000] = 1.0f; run (*e, L, R);
        int peaks = 0, at = -1; for (int i = 0; i < N; ++i) if (std::abs (L[(size_t) i]) > 0.05f) { ++peaks; at = i; }
        printf ("      impulse at %d (expected %d), value %.3f (expected 0.75), peaks %d\n", at, 1000 + e->latency(), at >= 0 ? L[(size_t) at] : 0, peaks);
        check (peaks == 1 && at == 1000 + e->latency() && std::abs (L[(size_t) at] - 0.75f) < 1e-3f, "loop latency aligned across paths");
    }
    {   // 5. chorus on path A only, merge pans A left B right -> stereo detected after merge
        auto e = fresh(); e->params[pChorusOn] = 1; e->params[pMgAPan] = -1; e->params[pMgBPan] = 1;
        Engine::Lanes ln {}; ln[mChorus] = kLaneA; e->setLanes (ln);
        auto L = sig, R = sig; run (*e, L, R);
        printf ("      stereo: in %.3f, after chorus %.3f, merge %.3f\n", e->stereoIn.load(), e->stereoOut[mChorus].load(), e->stereoMerge[0].load());
        check (e->stereoIn.load() < 0.001f && e->stereoOut[mChorus].load() > 0.01f && e->stereoMerge[0].load() > 0.01f, "stereo detection");
    }
    {   // 6. default layout = series: compare with an engine run through the same path explicitly
        auto e1 = fresh(); auto e2 = fresh();
        for (auto* e : { e1.get(), e2.get() }) { e->params[pChorusOn] = 1; e->params[pDelayOn] = 1; e->params[pReverbOn] = 1; }
        Engine::Lanes post {}; for (auto& v : post) v = kLanePost; e2->setLanes (post);
        auto L1 = sig, R1 = sig, L2 = sig, R2 = sig; run (*e1, L1, R1); run (*e2, L2, R2);
        float err = 0; for (int i = 0; i < N; ++i) err = std::max (err, std::abs (L1[(size_t) i] - L2[(size_t) i]));
        check (err == 0.0f, "all pedals in Pre == all in Post (series)");
    }
    printf (fails ? "%d FAILED\n" : "all routing tests passed\n", fails);
    return fails;
}
