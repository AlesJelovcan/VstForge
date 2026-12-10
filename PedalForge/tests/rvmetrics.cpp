// Reverb quality metrics: echo-density build-up, metallic ringing, stereo correlation, level
#ifndef ENGINE
#define ENGINE "../Source/PedalEngine.h"   // -DENGINE='"reference/reverb_v1/PedalEngine.h"' measures the old reverb
#endif
#include ENGINE
#include <complex>
#include <cstdio>
#include <memory>
#include <vector>
#include <string>
const int SR = 48000;
using cd = std::complex<double>;
static void fft (std::vector<cd>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap (a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = -2 * M_PI / (double) len; const cd wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len) { cd w (1); for (size_t j = 0; j < len / 2; ++j) { cd u = a[i + j], v = a[i + j + len / 2] * w; a[i + j] = u + v; a[i + j + len / 2] = u - v; w *= wl; } }
    }
}
int main (int argc, char** argv)
{
    const int type = std::atoi (argv[1]);
    const float decay = argc > 2 ? std::atof (argv[2]) : 0.5f;
    auto e = std::make_unique<pedal::Engine>();
    for (int m = 0; m < pedal::kNumModules; ++m) e->params[pedal::kOnParam[m]] = 0;
    e->params[pedal::pReverbOn] = 1; e->params[pedal::pRvMode] = (float) type; e->params[pedal::pRvMix] = 1;
    e->params[pedal::pRvDecay] = decay; e->params[pedal::pRvPredelay] = 0; e->params[pedal::pRvLowCut] = 20;
    if (argc > 3) e->params[pedal::pRvMod] = std::atof (argv[3]);
#ifdef NEWPARAMS
    if (argc > 4) e->params[pedal::pRvModRate] = std::atof (argv[4]);
#endif
    e->prepare (SR, 256);
    const int N = SR * 6, REP = 4;   // 4 impulses, 6 s apart: the spectrum is averaged over them (modulation moves)
    std::vector<float> L (N * REP, 0.0f), R (N * REP, 0.0f);
    for (int k = 0; k < REP; ++k) L[(size_t) k * N] = R[(size_t) k * N] = 1.0f;
    if (type < 0)   // reference: ideal tail = decaying noise (uncorrelated L/R), RT60 2 s
    {
        uint32_t r = 7;
        auto nz = [&r] { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return (float) (int32_t) r / 2147483648.0f; };
        for (int k = 0; k < REP; ++k) for (int i = 1; i < N; ++i) { const float env = std::pow (10.0f, -3.0f * (float) i / (2.0f * SR)) * 0.05f; L[(size_t) k * N + i] = nz() * env; R[(size_t) k * N + i] = nz() * env; }
        L[0] = R[0] = 1.0f;
    }
    else for (int i = 0; i < N * REP; i += 256) e->process (&L[i], &R[i], 256, 120);
    for (int k = 0; k < REP; ++k) { L[(size_t) k * N] -= 1.0f; R[(size_t) k * N] -= 1.0f; }   // remove the dry impulse
    // level (wet energy, dB)
    double en = 0; for (int i = 0; i < N; ++i) en += 0.5 * (L[i] * L[i] + R[i] * R[i]);
    // onset of the tail and echo density (Abel & Huang normalised echo density, 20 ms windows)
    int dense = -1;
    const int W = SR / 50;
    for (int s = 0; s + W < SR; s += SR / 200)
    {
        double sd = 0; for (int i = s; i < s + W; ++i) sd += (double) L[i] * L[i]; sd = std::sqrt (sd / W);
        if (sd < 1e-6) continue;
        int over = 0; for (int i = s; i < s + W; ++i) if (std::abs (L[i]) > sd) ++over;
        const double ned = (double) over / W / 0.3173;
        if (ned >= 0.9) { dense = s + W / 2; break; }
    }
    // tail: from 150 ms, Welch PSD, peak deviation from 1/3-octave smoothed spectrum (200 Hz - 8 kHz)
    const int start = SR * 15 / 100, FN = 8192;
    std::vector<double> psd (FN / 2, 0.0);
    int segs = 0;
    for (int rep = 0; rep < REP; ++rep)
    for (int s = start + rep * N; s + FN < start + rep * N + SR * 2; s += FN / 2, ++segs)
    {
        std::vector<cd> a (FN);
        for (int i = 0; i < FN; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * M_PI * i / FN); a[(size_t) i] = cd (L[s + i] * w, 0); }
        fft (a);
        for (int k = 0; k < FN / 2; ++k) psd[(size_t) k] += std::norm (a[(size_t) k]);
    }
    double ring = 0, ringF = 0;
    for (int k = 1; k < FN / 2; ++k)
    {
        const double f = (double) k * SR / FN;
        if (f < 200 || f > 5000) continue;
        const int lo = std::max (1, (int) (k / 1.122)), hi = std::min (FN / 2 - 1, (int) (k * 1.122));
        double sm = 0; for (int j = lo; j <= hi; ++j) sm += psd[(size_t) j]; sm /= (hi - lo + 1);
        if (sm > 0) { const double rr2 = 10 * std::log10 (psd[(size_t) k] / sm); if (rr2 > ring) { ring = rr2; ringF = f; } }
    }
    // stereo: correlation of the tail
    double lr = 0, ll = 0, rr = 0;
    for (int i = start; i < start + SR; ++i) { lr += L[i] * R[i]; ll += L[i] * L[i]; rr += R[i] * R[i]; }
    // RT60 estimate from Schroeder integral (-5 to -35 dB)
    std::vector<double> edc (N); double acc = 0;
    for (int i = N - 1; i >= 0; --i) { acc += 0.5 * (L[i] * L[i] + R[i] * R[i]); edc[(size_t) i] = acc; }
    int t5 = -1, t35 = -1;
    for (int i = 0; i < N; ++i) { const double db = 10 * std::log10 (edc[(size_t) i] / edc[0] + 1e-30); if (t5 < 0 && db < -5) t5 = i; if (t35 < 0 && db < -35) { t35 = i; break; } }
    const double rt = (t5 >= 0 && t35 > t5) ? (t35 - t5) * 2.0 / SR : -1;
    printf ("%7.1f dB  dense@%5.0f ms  ringing %5.1f dB  L/R corr %+.2f  RT60 %.2f s  (peak %.0f Hz)\n",
            10 * std::log10 (en + 1e-20), dense < 0 ? -1.0 : dense * 1000.0 / SR, ring, lr / std::sqrt (ll * rr + 1e-30), rt, ringF);
}
