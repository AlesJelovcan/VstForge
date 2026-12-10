#ifndef ENGINE
#define ENGINE "../Source/PedalEngine.h"   // -DENGINE='"reference/reverb_v1/PedalEngine.h"' measures the old reverb
#endif
#include ENGINE
#include <cstdio>
#include <memory>
#include <vector>
#include <cmath>
#include <cstdlib>
const int SR = 48000;
static float midiHz (double n) { return (float) (440.0 * std::pow (2.0, (n - 69) / 12.0)); }
struct Pluck
{
    std::vector<float> buf; size_t len = 0, pos = 0; float c = 0, apx = 0, apy = 0, damp = 0.997f; uint32_t rng = 1;
    float hp = 0, hpc = 0;
    void pluck (double hz, uint32_t seed, float weakFund = 0.0f)
    {
        const double total = SR / hz - 0.5;              // averaging filter adds half a sample
        len = (size_t) std::floor (total - 0.1); const double frac = total - (double) len;   // allpass covers 0.1..1.1
        c = (float) ((1.0 - frac) / (1.0 + frac));
        buf.assign (len, 0.0f); pos = 0; rng = seed | 1u; apx = apy = 0;
        float lp = 0;
        for (auto& v : buf) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; lp += ((float) (int32_t) rng / 2147483648.0f - lp) * 0.5f; v = lp; }
        hpc = weakFund > 0 ? 1.0f - std::exp (-2 * 3.14159f * 180.0f / SR) : 0.0f;
    }
    float tick()
    {
        const float y = buf[pos], nxt = buf[(pos + 1) % len];
        const float avg = damp * 0.5f * (y + nxt);
        const float ap = c * avg + apx - c * apy; apx = avg; apy = ap;   // fractional-delay tuning
        buf[pos] = ap;
        pos = (pos + 1) % len;
        if (hpc > 0) { hp += (y - hp) * hpc; return (y - hp) * 2.0f; }
        return y;
    }
};



// usage: rvab type decay seconds out.raw   (renders a short clean-guitar phrase, then lets the tail ring)
int main (int argc, char** argv)
{
    const int type = atoi (argv[1]); const float decay = atof (argv[2]); const float secs = atof (argv[3]);
    auto e = std::make_unique<pedal::Engine>();
    for (int m = 0; m < pedal::kNumModules; ++m) e->params[pedal::kOnParam[m]] = 0;
    e->params[pedal::pReverbOn] = 1; e->params[pedal::pRvMode] = (float) type; e->params[pedal::pRvDecay] = decay;
    e->params[pedal::pRvMix] = 0.45f; e->params[pedal::pRvPredelay] = 20;
    if (argc > 5) e->params[pedal::pRvShimmer] = atof (argv[5]);
    e->prepare (SR, 256);
    const int N = (int) (secs * SR);
    std::vector<float> L (N, 0.0f), R (N, 0.0f);
    // phrase: E minor arpeggio + a held note, then silence
    const double notes[] = { 64, 67, 71, 76, 74, 71, 67, 71, 79 };
    const double times[] = { 0, 0.3, 0.6, 0.9, 1.35, 1.65, 1.95, 2.25, 2.7 };
    Pluck p[9];
    for (int k = 0; k < 9; ++k) p[k].pluck (midiHz (notes[k]), 77u + (uint32_t) k * 13u);
    for (int k = 0; k < 9; ++k)
    {
        const int st = (int) (times[k] * SR), en = k < 8 ? (int) (times[k + 1] * SR) + 2000 : st + (int) (1.6 * SR);
        for (int i = st; i < std::min (en, N); ++i)
        {
            float env = 1.0f; if (i > en - 2000) env = (float) (en - i) / 2000.0f;
            const float v = p[k].tick() * 0.35f * env; L[i] += v; R[i] += v;
        }
    }
    for (int i = 0; i + 256 <= N; i += 256) e->process (&L[i], &R[i], 256, 120);
    std::vector<float> o (2 * (size_t) N);
    for (int i = 0; i < N; ++i) { o[2 * (size_t) i] = L[i]; o[2 * (size_t) i + 1] = R[i]; }
    FILE* f = fopen (argv[4], "wb"); fwrite (o.data(), 4, o.size(), f); fclose (f);
}
