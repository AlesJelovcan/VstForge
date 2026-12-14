#pragma once
// Every MasterForge parameter in one table (plain C++, no JUCE): the processor builds the host parameters from it,
// the engine reads values by index, the tests check presets against it.
// Never rename or remove an id (sessions and automation store them); append new ones at the end.
#include <array>
#include <cstring>
#include <vector>
#include <utility>

namespace mf
{
enum Kind { kFloat, kBool, kChoice };

struct ParamSpec
{
    const char* id;
    const char* name;
    float min, max, centre;   // centre <= 0: linear
    float def;
    const char* unit;
    Kind kind;
};

enum P
{
    pInGain, pOutGain, pCompare,
    pEqOn, pLowCut, pLsFreq, pLsGain, pB1Freq, pB1Gain, pB1Q, pB2Freq, pB2Gain, pB2Q, pHsFreq, pHsGain,
    pMbOn, pXLow, pXHigh, pMbAttack, pMbRelease,
    pThrLow, pRatioLow, pGainLow, pThrMid, pRatioMid, pGainMid, pThrHigh, pRatioHigh, pGainHigh, pSolo,
    pImgOn, pWidthLow, pWidthMid, pWidthHigh, pMonoBass,
    pSatOn, pDrive, pSatMix, pAirAmount, pAirFreq,
    pLimOn, pLimGain, pCeiling, pLimRelease, pTruePeak,
    kNumParams
};

inline const ParamSpec kSpecs[] {
    { "inGain",     "Input",           -24.0f,    24.0f,    0.0f,    0.0f, "dB", kFloat },
    { "outGain",    "Output",          -24.0f,     0.0f,    0.0f,    0.0f, "dB", kFloat },
    { "compare",    "Compare",           0.0f,     1.0f,    0.0f,    0.0f, "",   kBool },

    { "eqOn",       "EQ On",             0.0f,     1.0f,    0.0f,    1.0f, "",   kBool },
    { "lowCut",     "Low Cut",          10.0f,   300.0f,   40.0f,   20.0f, "Hz", kFloat },
    { "lsFreq",     "Low Freq",         30.0f,   400.0f,  100.0f,  100.0f, "Hz", kFloat },
    { "lsGain",     "Low Gain",        -12.0f,    12.0f,    0.0f,    0.0f, "dB", kFloat },
    { "b1Freq",     "Bell 1 Freq",      60.0f,  2000.0f,  350.0f,  300.0f, "Hz", kFloat },
    { "b1Gain",     "Bell 1 Gain",     -12.0f,    12.0f,    0.0f,    0.0f, "dB", kFloat },
    { "b1Q",        "Bell 1 Width",      0.3f,     6.0f,    1.0f,    0.8f, "",   kFloat },
    { "b2Freq",     "Bell 2 Freq",     500.0f, 12000.0f, 2500.0f, 3000.0f, "Hz", kFloat },
    { "b2Gain",     "Bell 2 Gain",     -12.0f,    12.0f,    0.0f,    0.0f, "dB", kFloat },
    { "b2Q",        "Bell 2 Width",      0.3f,     6.0f,    1.0f,    0.8f, "",   kFloat },
    { "hsFreq",     "High Freq",      2000.0f, 18000.0f, 8000.0f, 10000.0f, "Hz", kFloat },
    { "hsGain",     "High Gain",       -12.0f,    12.0f,    0.0f,    0.0f, "dB", kFloat },

    { "mbOn",       "Dynamics On",       0.0f,     1.0f,    0.0f,    1.0f, "",   kBool },
    { "xLow",       "Low/Mid Split",    60.0f,  1000.0f,  200.0f,  150.0f, "Hz", kFloat },
    { "xHigh",      "Mid/High Split", 1000.0f, 12000.0f, 3500.0f, 4000.0f, "Hz", kFloat },
    { "mbAttack",   "Attack",            1.0f,   100.0f,   15.0f,   20.0f, "ms", kFloat },
    { "mbRelease",  "Release",          20.0f,  1000.0f,  200.0f,  200.0f, "ms", kFloat },
    { "thrLow",     "Low Threshold",   -40.0f,     0.0f,    0.0f,  -12.0f, "dB", kFloat },
    { "ratioLow",   "Low Ratio",         1.0f,    10.0f,    3.0f,    1.0f, ":1", kFloat },
    { "gainLow",    "Low Makeup",       -6.0f,    12.0f,    0.0f,    0.0f, "dB", kFloat },
    { "thrMid",     "Mid Threshold",   -40.0f,     0.0f,    0.0f,  -12.0f, "dB", kFloat },
    { "ratioMid",   "Mid Ratio",         1.0f,    10.0f,    3.0f,    1.0f, ":1", kFloat },
    { "gainMid",    "Mid Makeup",       -6.0f,    12.0f,    0.0f,    0.0f, "dB", kFloat },
    { "thrHigh",    "High Threshold",  -40.0f,     0.0f,    0.0f,  -12.0f, "dB", kFloat },
    { "ratioHigh",  "High Ratio",        1.0f,    10.0f,    3.0f,    1.0f, ":1", kFloat },
    { "gainHigh",   "High Makeup",      -6.0f,    12.0f,    0.0f,    0.0f, "dB", kFloat },
    { "solo",       "Solo Band",         0.0f,     3.0f,    0.0f,    0.0f, "",   kChoice },

    { "imgOn",      "Width On",          0.0f,     1.0f,    0.0f,    1.0f, "",   kBool },
    { "widthLow",   "Low Width",         0.0f,     2.0f,    0.0f,    1.0f, "",   kFloat },
    { "widthMid",   "Mid Width",         0.0f,     2.0f,    0.0f,    1.0f, "",   kFloat },
    { "widthHigh",  "High Width",        0.0f,     2.0f,    0.0f,    1.0f, "",   kFloat },
    { "monoBass",   "Mono Bass",         0.0f,   300.0f,    0.0f,    0.0f, "Hz", kFloat },

    { "satOn",      "Saturation On",     0.0f,     1.0f,    0.0f,    0.0f, "",   kBool },
    { "drive",      "Drive",             0.0f,     1.0f,    0.0f,    0.3f, "",   kFloat },
    { "satMix",     "Saturation Mix",    0.0f,     1.0f,    0.0f,    1.0f, "",   kFloat },
    { "airAmount",  "Air",               0.0f,     1.0f,    0.0f,    0.0f, "",   kFloat },
    { "airFreq",    "Air Freq",       2000.0f, 16000.0f, 6000.0f, 8000.0f, "Hz", kFloat },

    { "limOn",      "Limiter On",        0.0f,     1.0f,    0.0f,    1.0f, "",   kBool },
    { "limGain",    "Push",              0.0f,    18.0f,    0.0f,    0.0f, "dB", kFloat },
    { "ceiling",    "Ceiling",          -6.0f,     0.0f,    0.0f,   -1.0f, "dB", kFloat },
    { "limRelease", "Limiter Release",   1.0f,   500.0f,   60.0f,   60.0f, "ms", kFloat },
    { "truePeak",   "True Peak",         0.0f,     1.0f,    0.0f,    1.0f, "",   kBool },
};
static_assert (sizeof (kSpecs) / sizeof (kSpecs[0]) == kNumParams, "kSpecs must match P");

inline const char* const kSoloChoices[] { "Off", "Low", "Mid", "High" };

using Settings = std::array<float, kNumParams>;

inline Settings defaults()
{
    Settings s {};
    for (int i = 0; i < kNumParams; ++i)
        s[(size_t) i] = kSpecs[i].def;
    return s;
}

inline int findParam (const char* id)
{
    for (int i = 0; i < kNumParams; ++i)
        if (std::strcmp (kSpecs[i].id, id) == 0)
            return i;
    return -1;
}

// ---------------------------------------------------------------- presets
// Starting points by style. Each one lists only what differs from the defaults.
struct Preset
{
    const char* name;
    std::vector<std::pair<const char*, float>> values;
};

inline const std::vector<Preset>& presets()
{
    static const std::vector<Preset> p {
        { "Clean Start", {} },
        { "Gentle Polish",  { {"lsGain", 0.8f}, {"hsGain", 1.2f}, {"hsFreq", 11000},
                              {"thrLow", -18}, {"ratioLow", 1.6f}, {"thrMid", -20}, {"ratioMid", 1.4f},
                              {"thrHigh", -22}, {"ratioHigh", 1.4f}, {"widthHigh", 1.1f},
                              {"limGain", 3}, {"ceiling", -1} } },
        { "Loud Pop",       { {"lsGain", 1.5f}, {"b1Freq", 300}, {"b1Gain", -1.0f}, {"hsGain", 2.0f},
                              {"thrLow", -20}, {"ratioLow", 2.5f}, {"gainLow", 1}, {"thrMid", -22}, {"ratioMid", 2},
                              {"gainMid", 1}, {"thrHigh", -24}, {"ratioHigh", 2}, {"gainHigh", 1.5f},
                              {"widthMid", 1.1f}, {"widthHigh", 1.25f}, {"monoBass", 120},
                              {"satOn", 1}, {"drive", 0.25f}, {"satMix", 0.5f}, {"airAmount", 0.25f},
                              {"limGain", 7}, {"ceiling", -1}, {"limRelease", 40} } },
        { "Rock Punch",     { {"lowCut", 30}, {"lsFreq", 80}, {"lsGain", 1.5f}, {"b1Freq", 400}, {"b1Gain", -1.5f},
                              {"b2Freq", 3000}, {"b2Gain", 1.0f}, {"mbAttack", 30}, {"mbRelease", 150},
                              {"thrLow", -16}, {"ratioLow", 3}, {"thrMid", -18}, {"ratioMid", 2}, {"thrHigh", -20},
                              {"ratioHigh", 2}, {"widthHigh", 1.15f}, {"monoBass", 100},
                              {"satOn", 1}, {"drive", 0.4f}, {"satMix", 0.6f}, {"limGain", 6}, {"limRelease", 50} } },
        { "Metal Wall",     { {"lowCut", 35}, {"lsFreq", 90}, {"lsGain", 1.0f}, {"b1Freq", 500}, {"b1Gain", -2.5f},
                              {"b1Q", 1.2f}, {"b2Freq", 2500}, {"b2Gain", -1.0f}, {"hsGain", 1.5f},
                              {"mbAttack", 10}, {"mbRelease", 120}, {"thrLow", -20}, {"ratioLow", 4},
                              {"thrMid", -20}, {"ratioMid", 2.5f}, {"thrHigh", -22}, {"ratioHigh", 3},
                              {"widthMid", 1.2f}, {"widthHigh", 1.3f}, {"monoBass", 140},
                              {"satOn", 1}, {"drive", 0.45f}, {"satMix", 0.5f}, {"limGain", 8}, {"limRelease", 30} } },
        { "Hip-Hop Low End",{ {"lsFreq", 70}, {"lsGain", 2.5f}, {"b1Freq", 250}, {"b1Gain", -1.5f},
                              {"hsGain", 1.0f}, {"xLow", 120}, {"thrLow", -18}, {"ratioLow", 3}, {"gainLow", 1},
                              {"mbAttack", 25}, {"thrMid", -20}, {"ratioMid", 1.8f}, {"thrHigh", -22}, {"ratioHigh", 2},
                              {"monoBass", 150}, {"widthHigh", 1.15f}, {"satOn", 1}, {"drive", 0.3f}, {"satMix", 0.5f},
                              {"limGain", 7}, {"limRelease", 80} } },
        { "Club Electronic",{ {"lowCut", 25}, {"lsFreq", 60}, {"lsGain", 2.0f}, {"hsGain", 2.0f}, {"hsFreq", 12000},
                              {"xLow", 120}, {"thrLow", -20}, {"ratioLow", 4}, {"mbAttack", 10}, {"mbRelease", 100},
                              {"thrMid", -22}, {"ratioMid", 2}, {"thrHigh", -24}, {"ratioHigh", 2.5f},
                              {"monoBass", 160}, {"widthMid", 1.2f}, {"widthHigh", 1.4f},
                              {"satOn", 1}, {"drive", 0.35f}, {"satMix", 0.4f}, {"airAmount", 0.3f},
                              {"limGain", 9}, {"ceiling", -0.8f}, {"limRelease", 30} } },
        { "Acoustic & Jazz",{ {"lowCut", 25}, {"b1Freq", 250}, {"b1Gain", -0.8f}, {"hsGain", 1.0f}, {"hsFreq", 12000},
                              {"mbAttack", 40}, {"mbRelease", 300}, {"thrLow", -22}, {"ratioLow", 1.5f},
                              {"thrMid", -24}, {"ratioMid", 1.3f}, {"thrHigh", -24}, {"ratioHigh", 1.3f},
                              {"limGain", 2}, {"ceiling", -1}, {"limRelease", 120} } },
        { "Warm Lo-fi",     { {"lowCut", 60}, {"hsFreq", 6000}, {"hsGain", -4}, {"b1Freq", 600}, {"b1Gain", 1.5f},
                              {"thrLow", -18}, {"ratioLow", 2}, {"thrMid", -18}, {"ratioMid", 2.5f}, {"thrHigh", -18},
                              {"ratioHigh", 3}, {"widthHigh", 0.8f}, {"monoBass", 200},
                              {"satOn", 1}, {"drive", 0.7f}, {"satMix", 0.8f}, {"limGain", 4}, {"limRelease", 100} } },
        { "Spoken Word",    { {"lowCut", 80}, {"b1Freq", 300}, {"b1Gain", -2}, {"b2Freq", 3500}, {"b2Gain", 2},
                              {"thrLow", -24}, {"ratioLow", 3}, {"thrMid", -24}, {"ratioMid", 3}, {"thrHigh", -26},
                              {"ratioHigh", 2.5f}, {"mbAttack", 10}, {"widthLow", 0}, {"widthMid", 0.6f}, {"widthHigh", 0.8f},
                              {"limGain", 6}, {"ceiling", -1.5f}, {"limRelease", 80} } },
    };
    return p;
}

inline Settings presetSettings (int index)
{
    auto s = defaults();
    if (index >= 0 && index < (int) presets().size())
        for (auto& [id, value] : presets()[(size_t) index].values)
            if (int i = findParam (id); i >= 0)
                s[(size_t) i] = value;
    return s;
}
} // namespace mf
